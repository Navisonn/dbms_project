#pragma once
#include <string>

struct Telemetry {
    double currentRPS = 0.0;
    double avgRPS10min = 0.0;
    double maxRPS10min = 0.0;
    double avgTime10sec = 0.0;
    double errorRate1min = 0.0;
    long long totalRequests = 0;
    long long totalErrors = 0;
};

class TelemetryCollector {
public:
    static TelemetryCollector& instance();

    void recordRequest(double timeMs, bool isError);
    Telemetry snapshot();
    std::string snapshotJson();

private:
    TelemetryCollector();

    struct SecondBucket {
        long long second = -1;
        int requests = 0;
        int errors = 0;
        double totalTimeMs = 0.0;
    };

    static const int WINDOW_SECONDS = 600;   // 10 minutes
    static const int MINUTE_SECONDS = 60;
    static const int TEN_SECONDS = 10;

    SecondBucket buckets[WINDOW_SECONDS];
    long long allRequests;
    long long allErrors;

    void resetBucketIfOld(int index, long long second);
    long long nowSecond() const;
};

Telemetry calculateTelemetry();
void recordRequest(double timeMs, bool isError);
