#pragma once

#include "port_analyzer.h"
#include "resource_monitor.h"
#include "circular_buffer.h"

#include <thread>
#include <mutex>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <string>

struct ResourceSnapshot {
    std::chrono::system_clock::time_point timestamp;
    std::vector<ResourceInfo> processes;
};

struct NetworkSnapshot {
    std::chrono::system_clock::time_point timestamp;
    std::vector<PortInfo> connections;
};

struct TelemetrySnapshot {
    std::optional<ResourceSnapshot> resources;
    std::optional<NetworkSnapshot> network;
    std::size_t resourceHistorySize = 0;
    std::size_t networkHistorySize = 0;
    std::string resourceError;
    std::string networkError;
};

class TelemetryEngine {
private:
    ResourceMonitor resourceMonitor;
    PortAnalyzer portAnalyzer;

    CircularBuffer<ResourceSnapshot> resourceHistory;
    CircularBuffer<NetworkSnapshot> networkHistory;

    mutable std::mutex resourceMutex;
    mutable std::mutex networkMutex;

    std::mutex waitMutex;
    std::condition_variable wakeup;

    std::atomic<bool> running{false};

    std::thread resourceThread;
    std::thread networkThread;

    std::string resourceError;
    std::string networkError;

    unsigned int intervalMs;

    void resourceLoop();
    void networkLoop();
    void waitForNextSample();

public:
    explicit TelemetryEngine(
        unsigned int interval = 1000,
        std::size_t historyCapacity = 60
    );

    ~TelemetryEngine();

    TelemetryEngine(const TelemetryEngine&) = delete;

    TelemetryEngine& operator=(
        const TelemetryEngine&
    ) = delete;

    void start();

    void stop();

    bool isRunning() const;

    TelemetrySnapshot getSnapshot() const;

    std::vector<ResourceSnapshot>
    getResourceHistory() const;

    std::vector<NetworkSnapshot>
    getNetworkHistory() const;
};