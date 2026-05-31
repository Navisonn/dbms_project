#pragma once

#include <chrono>
#include <string>

struct AccessLogEntry {
    std::string query;
    std::string clientId;
    std::string handlerId;
    std::chrono::system_clock::time_point startedAt;
    std::chrono::system_clock::time_point finishedAt;
    std::string status;
    int returnCode = 0;
};

class AccessLogger {
public:
    static AccessLogger& instance();
    void log(const AccessLogEntry& entry);

private:
    AccessLogger() = default;
};

std::string makeHandlerId();
