#pragma once

#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <thread>

struct StorageNodeInfo {
    int id;
    std::string host;
    int port;
    std::string restartCommand;
    bool alive;
    int failedChecks;
    int restartAttempts;
    std::chrono::system_clock::time_point lastCheck;
    std::chrono::system_clock::time_point lastSuccess;
};

class StorageNodeManager {
public:
    static StorageNodeManager& instance();

    bool addNode(const std::string& host, int port, const std::string& restartCommand = "");
    bool removeNode(const std::string& host, int port);
    std::string listNodesJson();

    void start();
    void stop();

private:
    StorageNodeManager();
    ~StorageNodeManager();
    StorageNodeManager(const StorageNodeManager&) = delete;
    StorageNodeManager& operator=(const StorageNodeManager&) = delete;

    void monitorLoop();
    bool checkNode(const std::string& host, int port, int timeoutMs);
    bool tryRestartNode(StorageNodeInfo& node);
    void logEvent(const std::string& message);
    std::string escapeJson(const std::string& value);
    std::string formatTime(std::chrono::system_clock::time_point value);

    static const int MAX_NODES = 64;
    StorageNodeInfo nodes[MAX_NODES];
    int nodeCount;
    int nextId;
    std::mutex mutex;
    std::thread monitorThread;
    std::atomic<bool> running;
};
