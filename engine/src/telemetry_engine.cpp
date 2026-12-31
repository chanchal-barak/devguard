#include "telemetry_engine.h"

#include <stdexcept>
#include <utility>

TelemetryEngine::TelemetryEngine(
    unsigned int interval,
    std::size_t historyCapacity
)
    : resourceHistory(historyCapacity),
      networkHistory(historyCapacity),
      intervalMs(interval) {

    if (intervalMs == 0) {
        throw std::invalid_argument(
            "Sampling interval must be positive"
        );
    }
}

TelemetryEngine::~TelemetryEngine() {
    stop();
}

void TelemetryEngine::start() {
    if (running.exchange(true)) {
        return;
    }

    try {
        resourceThread = std::thread(
            &TelemetryEngine::resourceLoop,
            this
        );

        networkThread = std::thread(
            &TelemetryEngine::networkLoop,
            this
        );
    } catch (...) {
        stop();
        throw;
    }
}

void TelemetryEngine::stop() {
    {
        std::lock_guard<std::mutex> lock(waitMutex);
        running.store(false);
    }

    wakeup.notify_all();

    if (resourceThread.joinable()) {
        resourceThread.join();
    }

    if (networkThread.joinable()) {
        networkThread.join();
    }
}

bool TelemetryEngine::isRunning() const {
    return running.load();
}

void TelemetryEngine::waitForNextSample() {
    std::unique_lock<std::mutex> lock(waitMutex);

    wakeup.wait_for(
        lock,
        std::chrono::milliseconds(intervalMs),
        [this]() {
            return !running.load();
        }
    );
}

void TelemetryEngine::resourceLoop() {
    while (running.load()) {
        try {
            auto processes =
                resourceMonitor.sample(intervalMs);

            ResourceSnapshot snapshot{
                std::chrono::system_clock::now(),
                std::move(processes)
            };

            {
                std::lock_guard<std::mutex>
                    lock(resourceMutex);

                resourceHistory.push(
                    std::move(snapshot)
                );

                resourceError.clear();
            }

        } catch (const std::exception& e) {
            {
                std::lock_guard<std::mutex>
                    lock(resourceMutex);

                resourceError = e.what();
            }

            waitForNextSample();
        }
    }
}

void TelemetryEngine::networkLoop() {
    while (running.load()) {
        try {
            auto connections =
                portAnalyzer.getConnections();

            NetworkSnapshot snapshot{
                std::chrono::system_clock::now(),
                std::move(connections)
            };

            {
                std::lock_guard<std::mutex>
                    lock(networkMutex);

                networkHistory.push(
                    std::move(snapshot)
                );

                networkError.clear();
            }

        } catch (const std::exception& e) {
            std::lock_guard<std::mutex>
                lock(networkMutex);

            networkError = e.what();
        }

        waitForNextSample();
    }
}

TelemetrySnapshot
TelemetryEngine::getSnapshot() const {
    TelemetrySnapshot snapshot;

    {
        std::lock_guard<std::mutex>
            lock(resourceMutex);

        snapshot.resources =
            resourceHistory.latest();

        snapshot.resourceHistorySize =
            resourceHistory.size();

        snapshot.resourceError = resourceError;
    }

    {
        std::lock_guard<std::mutex>
            lock(networkMutex);

        snapshot.network =
            networkHistory.latest();

        snapshot.networkHistorySize =
            networkHistory.size();

        snapshot.networkError = networkError;
    }

    return snapshot;
}

std::vector<ResourceSnapshot>
TelemetryEngine::getResourceHistory() const {
    std::lock_guard<std::mutex>
        lock(resourceMutex);

    return resourceHistory.history();
}

std::vector<NetworkSnapshot>
TelemetryEngine::getNetworkHistory() const {
    std::lock_guard<std::mutex>
        lock(networkMutex);

    return networkHistory.history();
}