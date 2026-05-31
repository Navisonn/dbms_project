#include "server/Telemetry.h"
#include <chrono>
#include <mutex>
#include "utils/ManualString.h"

static std::mutex telemetryMutex;

TelemetryCollector::TelemetryCollector()
    : allRequests(0), allErrors(0) {}

TelemetryCollector& TelemetryCollector::instance() {
    static TelemetryCollector collector;
    return collector;
}

long long TelemetryCollector::nowSecond() const {
    using namespace std::chrono;
    return duration_cast<seconds>(steady_clock::now().time_since_epoch()).count();
}

void TelemetryCollector::resetBucketIfOld(int index, long long second) {
    if (buckets[index].second != second) {
        buckets[index].second = second;
        buckets[index].requests = 0;
        buckets[index].errors = 0;
        buckets[index].totalTimeMs = 0.0;
    }
}

void TelemetryCollector::recordRequest(double timeMs, bool isError) {
    std::lock_guard<std::mutex> lock(telemetryMutex);

    long long currentSecond = nowSecond();
    int index = static_cast<int>(currentSecond % WINDOW_SECONDS);
    resetBucketIfOld(index, currentSecond);

    buckets[index].requests++;
    buckets[index].totalTimeMs += timeMs;
    allRequests++;

    if (isError) {
        buckets[index].errors++;
        allErrors++;
    }
}

Telemetry TelemetryCollector::snapshot() {
    std::lock_guard<std::mutex> lock(telemetryMutex);

    Telemetry t;
    long long currentSecond = nowSecond();
    t.totalRequests = allRequests;
    t.totalErrors = allErrors;

    int requestsLastSecond = 0;
    int total10min = 0;
    int maxOneSecond = 0;
    int secondsWithDataOrWindow = WINDOW_SECONDS;

    int requests10sec = 0;
    double time10sec = 0.0;

    int requests1min = 0;
    int errors1min = 0;

    for (int i = 0; i < WINDOW_SECONDS; ++i) {
        const SecondBucket& bucket = buckets[i];
        long long age = currentSecond - bucket.second;
        if (bucket.second < 0 || age < 0 || age >= WINDOW_SECONDS) {
            continue;
        }

        total10min += bucket.requests;
        if (bucket.requests > maxOneSecond) {
            maxOneSecond = bucket.requests;
        }

        if (age == 0) {
            requestsLastSecond += bucket.requests;
        }

        if (age < TEN_SECONDS) {
            requests10sec += bucket.requests;
            time10sec += bucket.totalTimeMs;
        }

        if (age < MINUTE_SECONDS) {
            requests1min += bucket.requests;
            errors1min += bucket.errors;
        }
    }

    t.currentRPS = static_cast<double>(requestsLastSecond);
    t.avgRPS10min = static_cast<double>(total10min) / secondsWithDataOrWindow;
    t.maxRPS10min = static_cast<double>(maxOneSecond);
    t.avgTime10sec = requests10sec > 0 ? time10sec / requests10sec : 0.0;
    t.errorRate1min = requests1min > 0 ? (100.0 * errors1min / requests1min) : 0.0;

    return t;
}

std::string TelemetryCollector::snapshotJson() {
    Telemetry t = snapshot();
    std::string out;
    out += "{\n";
    out += "  \"current_rps\": " + ManualString::doubleToString(t.currentRPS) + ",\n";
    out += "  \"avg_rps_10m\": " + ManualString::doubleToString(t.avgRPS10min) + ",\n";
    out += "  \"max_rps_10m\": " + ManualString::doubleToString(t.maxRPS10min) + ",\n";
    out += "  \"avg_time_ms_10s\": " + ManualString::doubleToString(t.avgTime10sec) + ",\n";
    out += "  \"error_rate_1m_percent\": " + ManualString::doubleToString(t.errorRate1min) + ",\n";
    out += "  \"total_requests\": " + ManualString::intToString(t.totalRequests) + ",\n";
    out += "  \"total_errors\": " + ManualString::intToString(t.totalErrors) + "\n";
    out += "}\n";
    return out;
}

Telemetry calculateTelemetry() {
    return TelemetryCollector::instance().snapshot();
}

void recordRequest(double timeMs, bool isError) {
    TelemetryCollector::instance().recordRequest(timeMs, isError);
}
