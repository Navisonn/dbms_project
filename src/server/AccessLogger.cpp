#include "server/AccessLogger.h"

#include <ctime>
#include <fstream>
#include <mutex>
#include "utils/ManualString.h"
#include <thread>

namespace {
std::mutex& logMutex() {
    static std::mutex m;
    return m;
}

std::string escapeField(const std::string& s) {
    return ManualString::jsonEscape(s);
}


std::string formatTime(std::chrono::system_clock::time_point tp) {
    auto t = std::chrono::system_clock::to_time_t(tp);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(tp.time_since_epoch()) % 1000;

    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif

    char dateBuf[32];
    std::strftime(dateBuf, sizeof(dateBuf), "%Y-%m-%d %H:%M:%S", &tm);

    std::string millis = ManualString::intToString(ms.count());
    while (millis.size() < 3) millis = "0" + millis;
    return std::string(dateBuf) + "." + millis;
}
} // namespace

AccessLogger& AccessLogger::instance() {
    static AccessLogger logger;
    return logger;
}

void AccessLogger::log(const AccessLogEntry& entry) {
    std::lock_guard<std::mutex> lock(logMutex());
    std::ofstream file("access.log", std::ios::app);
    if (!file.is_open()) return;

    auto durationMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        entry.finishedAt - entry.startedAt).count();

    file << "{"
         << "\"started_at\":\"" << formatTime(entry.startedAt) << "\","
         << "\"finished_at\":\"" << formatTime(entry.finishedAt) << "\","
         << "\"duration_ms\":" << durationMs << ","
         << "\"client_id\":\"" << escapeField(entry.clientId) << "\","
         << "\"handler_id\":\"" << escapeField(entry.handlerId) << "\","
         << "\"return_code\":" << entry.returnCode << ","
         << "\"status\":\"" << escapeField(entry.status) << "\","
         << "\"query\":\"" << escapeField(entry.query) << "\""
         << "}\n";
}

std::string makeHandlerId() {
    return ManualString::threadIdToString(std::this_thread::get_id());
}
