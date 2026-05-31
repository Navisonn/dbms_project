// Server.cpp
#include "server/Server.h"
#include "server/Telemetry.h"
#include "core/DBMS.h"
#include "parser/Parser.h"
#include "auth/AuthManager.h"
#include "server/AccessLogger.h"
#include "server/StorageNodeManager.h"
#include "utils/ManualString.h"
#include <iostream>
#include <string>
#include <thread>
#include <mutex>
#include <atomic>
#include <cstring>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <sstream>
#include <chrono>
#include <fstream>
#include <ctime>
#include <iomanip>
#include <cctype>

static DBMS dbms;
static std::atomic<int> activeConnections{0};
static std::atomic<int> totalRequests{0};
static std::atomic<int> totalErrors{0};


static void writeAccessLog(const std::string& query,
                           const std::string& clientId,
                           const std::string& handlerId,
                           std::chrono::system_clock::time_point startedAt,
                           std::chrono::system_clock::time_point finishedAt,
                           const std::string& status,
                           int returnCode) {
    AccessLogEntry entry;
    entry.query = query;
    entry.clientId = clientId;
    entry.handlerId = handlerId;
    entry.startedAt = startedAt;
    entry.finishedAt = finishedAt;
    entry.status = status;
    entry.returnCode = returnCode;
    AccessLogger::instance().log(entry);
}

static void writeHeartbeatLog(const std::string& msg) {
    static std::ofstream log("heartbeat.log", std::ios::app);
    auto now = std::chrono::system_clock::now();
    auto t = std::chrono::system_clock::to_time_t(now);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()) % 1000;
    
    log << std::put_time(std::localtime(&t), "%Y-%m-%d %H:%M:%S")
        << "." << std::setfill('0') << std::setw(3) << ms.count()
        << " | " << msg << "\n";
    log.flush();
}

void handleClient(int clientSocket) {
    activeConnections++;
    
    sockaddr_in addr{};
    socklen_t len = sizeof(addr);
    getpeername(clientSocket, (sockaddr*)&addr, &len);
    char clientIP[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &addr.sin_addr, clientIP, sizeof(clientIP));
    std::string clientId = std::string(clientIP) + ":" + ManualString::intToString(ntohs(addr.sin_port));
    std::string handlerId = makeHandlerId();
    
    writeHeartbeatLog("Client connected: " + clientId);
    
    char buffer[8192];
    std::string currentUser;
    std::string currentToken;
    
    while (true) {
        memset(buffer, 0, sizeof(buffer));
        int bytesRead = recv(clientSocket, buffer, sizeof(buffer) - 1, 0);
        
        if (bytesRead <= 0) {
            writeHeartbeatLog("Client disconnected: " + clientId);
            activeConnections--;
            close(clientSocket);
            return;
        }
        
        std::string request(buffer);
        while (!request.empty() && (request.back() == '\n' || request.back() == '\r'))
            request.pop_back();
        
        if (request.empty()) continue;
        
        if (request == "exit" || request == "quit") {
            std::string bye = "Bye.\n";
            send(clientSocket, bye.c_str(), bye.size(), 0);
            writeHeartbeatLog("Client disconnected: " + clientId);
            activeConnections--;
            close(clientSocket);
            return;
        }
        
        if (request == "PING") {
            std::string pong = "PONG\n";
            send(clientSocket, pong.c_str(), pong.size(), 0);
            continue;
        }
        


        if (request.rfind("ADD_STORAGE ", 0) == 0) {
            std::stringstream ss(request);
            std::string command, host, restartCommand;
            int storagePort = 0;
            ss >> command >> host >> storagePort;
            std::getline(ss, restartCommand);
            while (!restartCommand.empty() && std::isspace(static_cast<unsigned char>(restartCommand.front())))
                restartCommand.erase(restartCommand.begin());

            auto startedAt = std::chrono::system_clock::now();
            bool ok = !host.empty() && storagePort > 0 &&
                      StorageNodeManager::instance().addNode(host, storagePort, restartCommand);
            auto finishedAt = std::chrono::system_clock::now();
            std::string response = ok ? "OK: storage node added\n" : "ERROR: invalid storage node\n";
            recordRequest(0.0, !ok);
            writeAccessLog(request, clientId, handlerId, startedAt, finishedAt, ok ? "OK" : "ERROR", ok ? 0 : 1);
            send(clientSocket, response.c_str(), response.size(), 0);
            continue;
        }

        if (request.rfind("REMOVE_STORAGE ", 0) == 0) {
            std::stringstream ss(request);
            std::string command, host;
            int storagePort = 0;
            ss >> command >> host >> storagePort;

            auto startedAt = std::chrono::system_clock::now();
            bool ok = !host.empty() && storagePort > 0 &&
                      StorageNodeManager::instance().removeNode(host, storagePort);
            auto finishedAt = std::chrono::system_clock::now();
            std::string response = ok ? "OK: storage node removed\n" : "ERROR: storage node not found\n";
            recordRequest(0.0, !ok);
            writeAccessLog(request, clientId, handlerId, startedAt, finishedAt, ok ? "OK" : "ERROR", ok ? 0 : 1);
            send(clientSocket, response.c_str(), response.size(), 0);
            continue;
        }

        if (request == "STORAGE_NODES") {
            auto startedAt = std::chrono::system_clock::now();
            std::string response = StorageNodeManager::instance().listNodesJson();
            auto finishedAt = std::chrono::system_clock::now();
            recordRequest(0.0, false);
            writeAccessLog(request, clientId, handlerId, startedAt, finishedAt, "OK", 0);
            send(clientSocket, response.c_str(), response.size(), 0);
            continue;
        }

        if (request == "METRICS" || request == "TELEMETRY") {
            auto startedAt = std::chrono::system_clock::now();
            auto startTime = std::chrono::steady_clock::now();
            std::string response = TelemetryCollector::instance().snapshotJson();
            auto endTime = std::chrono::steady_clock::now();
            auto finishedAt = std::chrono::system_clock::now();
            double elapsedMs = std::chrono::duration<double, std::milli>(endTime - startTime).count();
            recordRequest(elapsedMs, false);
            writeAccessLog(request, clientId, handlerId, startedAt, finishedAt, "OK", 0);
            send(clientSocket, response.c_str(), response.size(), 0);
            continue;
        }

        if (request.rfind("AUTH ", 0) == 0) {
            auto startedAt = std::chrono::system_clock::now();
            std::string token = request.substr(5);
            while (!token.empty() && std::isspace(static_cast<unsigned char>(token.front()))) token.erase(token.begin());
            while (!token.empty() && std::isspace(static_cast<unsigned char>(token.back()))) token.pop_back();

            std::string user = AuthManager::instance().getUsername(token);
            if (user.empty()) {
                std::string resp = "ERROR: invalid token\n";
                auto finishedAt = std::chrono::system_clock::now();
                totalErrors++;
                recordRequest(0.0, true);
                writeAccessLog(request, clientId, handlerId, startedAt, finishedAt, "AUTH_FAILED", 401);
                send(clientSocket, resp.c_str(), resp.size(), 0);
            } else {
                currentToken = token;
                currentUser = user;
                std::string resp = "OK: authenticated as " + currentUser + "\n";
                auto finishedAt = std::chrono::system_clock::now();
                writeAccessLog("AUTH <token>", clientId, handlerId, startedAt, finishedAt, "OK", 0);
                send(clientSocket, resp.c_str(), resp.size(), 0);
            }
            continue;
        }

        std::string firstWord;
        {
            std::stringstream tmp(request);
            tmp >> firstWord;
            for (auto& c : firstWord) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        }

        bool publicCommand = firstWord == "REGISTER" || firstWord == "LOGIN" || firstWord == "PING";
        if (currentUser.empty() && !publicCommand) {
            auto startedAt = std::chrono::system_clock::now();
            auto finishedAt = std::chrono::system_clock::now();
            std::string resp = "ERROR: authentication required. Send AUTH <jwt-token> first.\n";
            totalErrors++;
            recordRequest(0.0, true);
            writeAccessLog(request, clientId, handlerId, startedAt, finishedAt, "AUTH_REQUIRED", 401);
            send(clientSocket, resp.c_str(), resp.size(), 0);
            continue;
        }

        totalRequests++;
        
        auto startedAt = std::chrono::system_clock::now();
        auto startTime = std::chrono::steady_clock::now();
        
        std::stringstream capture;
        auto oldBuf = std::cout.rdbuf(capture.rdbuf());
        
        bool isError = false;
        try {
            Parser::executeAs(request, dbms, currentUser);
        } catch (const std::exception& e) {
            isError = true;
            totalErrors++;
            capture << "Error: " << e.what() << "\n";
        }
        
        std::cout.rdbuf(oldBuf);
        
        auto endTime = std::chrono::steady_clock::now();
        auto finishedAt = std::chrono::system_clock::now();
        double elapsedMs = std::chrono::duration<double, std::milli>(endTime - startTime).count();
        recordRequest(elapsedMs, isError);
        
        std::string response = capture.str();
        if (response.empty()) response = "OK.\n";

        int returnCode = isError ? 1 : 0;
        std::string status = isError ? "ERROR" : "OK";
        writeAccessLog(request, clientId, handlerId, startedAt, finishedAt, status, returnCode);
        
        send(clientSocket, response.c_str(), response.size(), 0);
    }
}

void heartbeatLoop() {
    while (true) {
        std::this_thread::sleep_for(std::chrono::seconds(5));
        
        auto t = calculateTelemetry();
        
        writeHeartbeatLog("HEARTBEAT | active: " + ManualString::intToString(activeConnections.load()) +
                          " | requests: " + ManualString::intToString(totalRequests.load()) +
                          " | errors: " + ManualString::intToString(totalErrors.load()) +
                          " | rps: " + ManualString::intToString(t.currentRPS) +
                          " | avg_rps_10m: " + ManualString::intToString(t.avgRPS10min) +
                          " | max_rps_10m: " + ManualString::intToString(t.maxRPS10min) +
                          " | avg_time_10s_ms: " + ManualString::intToString(t.avgTime10sec) +
                          " | error_rate_1m: " + ManualString::intToString(t.errorRate1min));
        
        std::cout << "[HEARTBEAT] Active: " << activeConnections.load()
                  << " | Requests: " << totalRequests.load()
                  << " | Errors: " << totalErrors.load()
                  << " | RPS: " << t.currentRPS
                  << " | AvgRPS(10m): " << t.avgRPS10min
                  << " | MaxRPS(10m): " << t.maxRPS10min
                  << " | AvgTime(10s): " << t.avgTime10sec << "ms"
                  << " | ErrRate(1m): " << t.errorRate1min << "%"
                  << std::endl;
    }
}

void startServer(int port) {
    int serverSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (serverSocket < 0) {
        std::cerr << "Cannot create socket\n";
        return;
    }
    
    int opt = 1;
    setsockopt(serverSocket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    
    sockaddr_in serverAddr{};
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_addr.s_addr = INADDR_ANY;
    serverAddr.sin_port = htons(port);
    
    if (bind(serverSocket, (sockaddr*)&serverAddr, sizeof(serverAddr)) < 0) {
        std::cerr << "Bind failed\n";
        close(serverSocket);
        return;
    }
    
    listen(serverSocket, 10);
    
    std::cout << "Server listening on port " << port << "...\n";
    writeHeartbeatLog("Server started on port " + ManualString::intToString(port));
    
    std::thread(heartbeatLoop).detach();
    StorageNodeManager::instance().start();
    
    while (true) {
        sockaddr_in clientAddr{};
        socklen_t clientLen = sizeof(clientAddr);
        int clientSocket = accept(serverSocket, (sockaddr*)&clientAddr, &clientLen);
        
        if (clientSocket < 0) continue;
        
        std::thread(handleClient, clientSocket).detach();
    }
    
    close(serverSocket);
}