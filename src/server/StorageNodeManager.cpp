#include "server/StorageNodeManager.h"

#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <netinet/in.h>
#include "utils/ManualString.h"
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

StorageNodeManager& StorageNodeManager::instance() {
    static StorageNodeManager manager;
    return manager;
}

StorageNodeManager::StorageNodeManager()
    : nodeCount(0), nextId(1), running(false) {}

StorageNodeManager::~StorageNodeManager() {
    stop();
}

bool StorageNodeManager::addNode(const std::string& host, int port, const std::string& restartCommand) {
    std::lock_guard<std::mutex> lock(mutex);

    for (int i = 0; i < nodeCount; ++i) {
        if (nodes[i].host == host && nodes[i].port == port) {
            nodes[i].restartCommand = restartCommand;
            logEvent("Updated storage node " + host + ":" + ManualString::intToString(port));
            return true;
        }
    }

    if (nodeCount >= MAX_NODES) {
        logEvent("Cannot add storage node: node limit reached");
        return false;
    }

    StorageNodeInfo node;
    node.id = nextId++;
    node.host = host;
    node.port = port;
    node.restartCommand = restartCommand;
    node.alive = false;
    node.failedChecks = 0;
    node.restartAttempts = 0;
    node.lastCheck = std::chrono::system_clock::time_point{};
    node.lastSuccess = std::chrono::system_clock::time_point{};

    nodes[nodeCount++] = node;
    logEvent("Added storage node #" + ManualString::intToString(node.id) + " " + host + ":" + ManualString::intToString(port));
    return true;
}

bool StorageNodeManager::removeNode(const std::string& host, int port) {
    std::lock_guard<std::mutex> lock(mutex);

    for (int i = 0; i < nodeCount; ++i) {
        if (nodes[i].host == host && nodes[i].port == port) {
            int removedId = nodes[i].id;
            for (int j = i; j < nodeCount - 1; ++j) {
                nodes[j] = nodes[j + 1];
            }
            --nodeCount;
            logEvent("Removed storage node #" + ManualString::intToString(removedId) + " " + host + ":" + ManualString::intToString(port));
            return true;
        }
    }

    return false;
}

std::string StorageNodeManager::listNodesJson() {
    std::lock_guard<std::mutex> lock(mutex);
    std::string out = "[";
    for (int i = 0; i < nodeCount; ++i) {
        if (i > 0) out += ",";
        out += "{";
        out += "\"id\":" + ManualString::intToString(nodes[i].id) + ",";
        out += "\"host\":\"" + escapeJson(nodes[i].host) + "\",";
        out += "\"port\":" + ManualString::intToString(nodes[i].port) + ",";
        out += "\"alive\":";
        out += nodes[i].alive ? "true," : "false,";
        out += "\"failed_checks\":" + ManualString::intToString(nodes[i].failedChecks) + ",";
        out += "\"restart_attempts\":" + ManualString::intToString(nodes[i].restartAttempts) + ",";
        out += "\"last_check\":\"" + formatTime(nodes[i].lastCheck) + "\",";
        out += "\"last_success\":\"" + formatTime(nodes[i].lastSuccess) + "\"";
        out += "}";
    }
    out += "]\n";
    return out;
}

void StorageNodeManager::start() {
    bool expected = false;
    if (!running.compare_exchange_strong(expected, true)) return;
    monitorThread = std::thread(&StorageNodeManager::monitorLoop, this);
}

void StorageNodeManager::stop() {
    bool expected = true;
    if (!running.compare_exchange_strong(expected, false)) return;
    if (monitorThread.joinable()) monitorThread.join();
}

void StorageNodeManager::monitorLoop() {
    while (running.load()) {
        std::this_thread::sleep_for(std::chrono::seconds(3));

        StorageNodeInfo snapshot[MAX_NODES];
        int count = 0;
        {
            std::lock_guard<std::mutex> lock(mutex);
            count = nodeCount;
            for (int i = 0; i < count; ++i) snapshot[i] = nodes[i];
        }

        for (int i = 0; i < count; ++i) {
            bool ok = checkNode(snapshot[i].host, snapshot[i].port, 1000);

            std::lock_guard<std::mutex> lock(mutex);
            for (int j = 0; j < nodeCount; ++j) {
                if (nodes[j].id != snapshot[i].id) continue;

                nodes[j].lastCheck = std::chrono::system_clock::now();
                if (ok) {
                    if (!nodes[j].alive) {
                        logEvent("Storage node is alive again #" + ManualString::intToString(nodes[j].id));
                    }
                    nodes[j].alive = true;
                    nodes[j].failedChecks = 0;
                    nodes[j].lastSuccess = nodes[j].lastCheck;
                } else {
                    nodes[j].alive = false;
                    nodes[j].failedChecks++;
                    logEvent("Storage node heartbeat failed #" + ManualString::intToString(nodes[j].id) +
                             " failure=" + ManualString::intToString(nodes[j].failedChecks));

                    if (nodes[j].failedChecks >= 2) {
                        tryRestartNode(nodes[j]);
                        nodes[j].failedChecks = 0;
                    }
                }
                break;
            }
        }
    }
}

bool StorageNodeManager::checkNode(const std::string& host, int port, int timeoutMs) {
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) return false;

    int flags = fcntl(sock, F_GETFL, 0);
    fcntl(sock, F_SETFL, flags | O_NONBLOCK);

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (inet_pton(AF_INET, host.c_str(), &addr.sin_addr) <= 0) {
        close(sock);
        return false;
    }

    int connectResult = connect(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
    if (connectResult < 0 && errno != EINPROGRESS) {
        close(sock);
        return false;
    }

    fd_set writeSet;
    FD_ZERO(&writeSet);
    FD_SET(sock, &writeSet);

    timeval timeout{};
    timeout.tv_sec = timeoutMs / 1000;
    timeout.tv_usec = (timeoutMs % 1000) * 1000;

    int ready = select(sock + 1, nullptr, &writeSet, nullptr, &timeout);
    if (ready <= 0) {
        close(sock);
        return false;
    }

    int socketError = 0;
    socklen_t errLen = sizeof(socketError);
    getsockopt(sock, SOL_SOCKET, SO_ERROR, &socketError, &errLen);
    if (socketError != 0) {
        close(sock);
        return false;
    }

    fcntl(sock, F_SETFL, flags);
    const char* ping = "PING\n";
    send(sock, ping, std::strlen(ping), 0);

    char buffer[32];
    std::memset(buffer, 0, sizeof(buffer));
    ssize_t received = recv(sock, buffer, sizeof(buffer) - 1, 0);
    close(sock);

    if (received <= 0) return false;
    std::string response(buffer);
    return response.find("PONG") != std::string::npos;
}

bool StorageNodeManager::tryRestartNode(StorageNodeInfo& node) {
    node.restartAttempts++;

    if (node.restartCommand.empty()) {
        logEvent("Restart required for storage node #" + ManualString::intToString(node.id) +
                 ", but restart command is empty");
        return false;
    }

    std::string command = node.restartCommand + " &";
    int result = std::system(command.c_str());
    logEvent("Restart command for storage node #" + ManualString::intToString(node.id) +
             " returned " + ManualString::intToString(result));
    return result == 0;
}

void StorageNodeManager::logEvent(const std::string& message) {
    std::ofstream log("storage_heartbeat.log", std::ios::app);
    log << formatTime(std::chrono::system_clock::now()) << " | " << message << "\n";
}

std::string StorageNodeManager::escapeJson(const std::string& value) {
    return ManualString::jsonEscape(value);
}


std::string StorageNodeManager::formatTime(std::chrono::system_clock::time_point value) {
    if (value.time_since_epoch().count() == 0) return "never";

    std::time_t raw = std::chrono::system_clock::to_time_t(value);
    std::tm tmValue{};
    localtime_r(&raw, &tmValue);

    char buffer[32];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &tmValue);
    return std::string(buffer);
}
