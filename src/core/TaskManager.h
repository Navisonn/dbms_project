// TaskManager.h
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <mutex>
#include <chrono>
#include <stdexcept>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#include "utils/ManualString.h"

// GUID v4 generator. It is good enough for request identifiers in this coursework
// project and keeps the asynchronous API independent from platform-specific UUID
// libraries.
inline std::string generateGUID() {
    static std::atomic<unsigned long long> counter{1};

    unsigned long long now = static_cast<unsigned long long>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count());
    unsigned long long id = counter.fetch_add(1);
    unsigned long long mix = now ^ (id * 0x9E3779B97F4A7C15ULL);

    const char* hex = "0123456789abcdef";
    char buf[37];
    int groups[5] = {8, 4, 4, 4, 12};
    int pos = 0;
    int nibble = 0;

    for (int g = 0; g < 5; ++g) {
        if (g > 0) buf[pos++] = '-';
        for (int i = 0; i < groups[g]; ++i) {
            unsigned long long shifted = (mix >> ((nibble % 16) * 4));
            int value = static_cast<int>(shifted & 0xFULL);
            if (g == 2 && i == 0) value = 4;        // UUID version 4 marker
            if (g == 3 && i == 0) value = 8 + (value % 4); // UUID variant marker
            buf[pos++] = hex[value];
            ++nibble;
            if (nibble % 16 == 0) mix = mix * 6364136223846793005ULL + 1ULL;
        }
    }
    buf[pos] = '\0';
    return std::string(buf);
}

enum class TaskStatus {
    PENDING,
    RUNNING,
    COMPLETED,
    ERROR
};

inline std::string taskStatusToString(TaskStatus status) {
    switch (status) {
        case TaskStatus::PENDING: return "PENDING";
        case TaskStatus::RUNNING: return "RUNNING";
        case TaskStatus::COMPLETED: return "COMPLETED";
        case TaskStatus::ERROR: return "ERROR";
    }
    return "UNKNOWN";
}

struct Task {
    std::string id;
    TaskStatus status = TaskStatus::PENDING;
    std::string result;
    std::string error;
    std::function<std::string()> work;
};

class TaskManager {
public:
    static TaskManager& instance() {
        static TaskManager manager;
        return manager;
    }

    TaskManager(const TaskManager&) = delete;
    TaskManager& operator=(const TaskManager&) = delete;

    std::string submit(std::function<std::string()> func) {
        ensureStarted();

        Task task;
        task.id = generateGUID();
        task.status = TaskStatus::PENDING;
        task.work = std::move(func);

        {
            std::lock_guard<std::mutex> lock(mtx);
            const std::string id = task.id;
            tasks.emplace(id, std::move(task));
            queue.push_back(id);
            cv.notify_one();
            return id;
        }
    }

    TaskStatus getStatus(const std::string& id) const {
        std::lock_guard<std::mutex> lock(mtx);
        return getTaskLocked(id).status;
    }

    std::string getStatusString(const std::string& id) const {
        return taskStatusToString(getStatus(id));
    }

    std::string getResult(const std::string& id) const {
        std::lock_guard<std::mutex> lock(mtx);
        const Task& task = getTaskLocked(id);

        if (task.status == TaskStatus::ERROR) {
            throw std::runtime_error(task.error.empty() ? "Task failed" : task.error);
        }
        if (task.status == TaskStatus::PENDING || task.status == TaskStatus::RUNNING) {
            throw std::runtime_error("Task is not completed yet. Current status: " + taskStatusToString(task.status));
        }
        return task.result;
    }

    std::size_t pendingCount() const {
        std::lock_guard<std::mutex> lock(mtx);
        return queue.size();
    }

    std::size_t workerCount() const {
        return workersStarted ? workers.size() : 0;
    }

    void start(std::size_t count = 2) {
        std::lock_guard<std::mutex> lock(startMtx);
        if (workersStarted) return;

        if (count == 0) count = 1;
        stopping = false;
        workers.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            workers.emplace_back([this]() { workerLoop(); });
        }
        workersStarted = true;
    }

    void shutdown() {
        {
            std::lock_guard<std::mutex> lock(startMtx);
            if (!workersStarted) return;
            {
                std::lock_guard<std::mutex> taskLock(mtx);
                stopping = true;
            }
            cv.notify_all();
        }

        for (auto& worker : workers) {
            if (worker.joinable()) worker.join();
        }
        workers.clear();
        workersStarted = false;
    }

private:
    TaskManager() = default;

    ~TaskManager() {
        shutdown();
    }

    void ensureStarted() {
        if (!workersStarted) {
            start(2);
        }
    }

    Task& getTaskLocked(const std::string& id) {
        auto it = tasks.find(id);
        if (it == tasks.end()) throw std::runtime_error("Task not found: " + id);
        return it->second;
    }

    const Task& getTaskLocked(const std::string& id) const {
        auto it = tasks.find(id);
        if (it == tasks.end()) throw std::runtime_error("Task not found: " + id);
        return it->second;
    }

    void workerLoop() {
        while (true) {
            std::string id;
            std::function<std::string()> work;

            {
                std::unique_lock<std::mutex> lock(mtx);
                cv.wait(lock, [this]() { return stopping || !queue.empty(); });

                if (stopping && queue.empty()) return;

                id = queue.front();
                queue.pop_front();

                Task& task = getTaskLocked(id);
                task.status = TaskStatus::RUNNING;
                work = task.work;
            }

            try {
                std::string result = work ? work() : std::string();
                std::lock_guard<std::mutex> lock(mtx);
                Task& task = getTaskLocked(id);
                task.status = TaskStatus::COMPLETED;
                task.result = std::move(result);
                task.work = nullptr;
            } catch (const std::exception& e) {
                std::lock_guard<std::mutex> lock(mtx);
                Task& task = getTaskLocked(id);
                task.status = TaskStatus::ERROR;
                task.error = e.what();
                task.work = nullptr;
            } catch (...) {
                std::lock_guard<std::mutex> lock(mtx);
                Task& task = getTaskLocked(id);
                task.status = TaskStatus::ERROR;
                task.error = "Unknown task error";
                task.work = nullptr;
            }
        }
    }

    mutable std::mutex mtx;
    std::condition_variable cv;
    std::unordered_map<std::string, Task> tasks;
    std::deque<std::string> queue;

    std::mutex startMtx;
    std::vector<std::thread> workers;
    bool workersStarted = false;
    bool stopping = false;
};
