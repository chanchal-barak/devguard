#include "experiment_runner.h"
#include "resource_monitor.h"

#include <iostream>
#include <iomanip>
#include <chrono>
#include <thread>
#include <stdexcept>

namespace {

using Clock = std::chrono::steady_clock;

long long elapsedMs(
    Clock::time_point start
) {
    return std::chrono::duration_cast<
        std::chrono::milliseconds
    >(Clock::now() - start).count();
}

std::string stateName(
    ExperimentState state
) {
    switch (state) {
        case ExperimentState::Initializing:
            return "INITIALIZING";

        case ExperimentState::Baseline:
            return "BASELINE";

        case ExperimentState::Injecting:
            return "INJECTING";

        case ExperimentState::Observing:
            return "OBSERVING";

        case ExperimentState::Recovering:
            return "RECOVERING";

        case ExperimentState::Verifying:
            return "VERIFYING";

        case ExperimentState::Completed:
            return "COMPLETED";

        case ExperimentState::Failed:
            return "FAILED";
    }

    return "UNKNOWN";
}

void recordEvent(
    ExperimentResult& result,
    Clock::time_point start,
    ExperimentState state,
    const std::string& message
) {
    result.timeline.push_back({
        elapsedMs(start),
        state,
        message
    });
}

void require(
    bool condition,
    const std::string& message
) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

std::optional<double> sampleCpu(
    DWORD pid
) {
    ResourceMonitor monitor;

    auto processes = monitor.sample(1000);

    for (const auto& item : processes) {
        if (item.process.pid == pid) {
            return item.cpuUsage;
        }
    }

    return std::nullopt;
}

bool waitForExit(
    ProcessManager& manager,
    unsigned int timeoutMs
) {
    auto start = Clock::now();

    while (manager.isRunning()) {
        if (elapsedMs(start) >= timeoutMs) {
            return false;
        }

        std::this_thread::sleep_for(
            std::chrono::milliseconds(20)
        );
    }

    return true;
}

}

ExperimentResult
ExperimentRunner::runCrashExperiment(
    const DependencyGraph& graph,
    const std::string& target,
    int maxRecoveryTimeMs
) const {
    ExperimentResult result;

    result.name = "Process Crash Recovery";

    auto start = Clock::now();

    ProcessManager manager;
    FaultInjector injector;

    try {
        recordEvent(
            result, start,
            ExperimentState::Initializing,
            "Preparing dedicated test process"
        );

        manager.startTestService();

        result.originalPid = manager.getPid();

        std::this_thread::sleep_for(
            std::chrono::milliseconds(500)
        );

        require(
            manager.isRunning(),
            "Baseline process is not running"
        );

        recordEvent(
            result, start,
            ExperimentState::Baseline,
            "Baseline process verified"
        );

        recordEvent(
            result, start,
            ExperimentState::Injecting,
            "Injecting controlled process failure"
        );

        auto faultTime = Clock::now();

        injector.injectCrash(manager);

        require(
            !manager.isRunning(),
            "Process termination was not detected"
        );

        auto detectedTime = Clock::now();

        result.detectionMs =
            elapsedMs(faultTime);

        auto exitCode = manager.getExitCode();

        require(
            exitCode.has_value() &&
            *exitCode == 100,
            "Unexpected controlled exit code"
        );

        recordEvent(
            result, start,
            ExperimentState::Observing,
            "Controlled failure confirmed"
        );

        result.affectedServices =
            graph.getAffectedServices(target);

        recordEvent(
            result, start,
            ExperimentState::Observing,
            "Simulated dependency impact calculated for "
                + target
        );

        recordEvent(
            result, start,
            ExperimentState::Recovering,
            "Restarting owned test process"
        );

        manager.startTestService();

        result.recoveredPid = manager.getPid();

        recordEvent(
            result, start,
            ExperimentState::Verifying,
            "Observing recovery stability"
        );

        auto stabilityStart = Clock::now();

        while (elapsedMs(stabilityStart) < 1000) {
            require(
                manager.isRunning(),
                "Recovered process exited unexpectedly"
            );

            std::this_thread::sleep_for(
                std::chrono::milliseconds(50)
            );
        }

        require(
            manager.isRunning(),
            "Recovery verification failed"
        );

        auto verifiedTime = Clock::now();

        result.recoveryMs =
            std::chrono::duration_cast<
                std::chrono::milliseconds
            >(verifiedTime - detectedTime).count();

        result.disruptionMs =
            std::chrono::duration_cast<
                std::chrono::milliseconds
            >(verifiedTime - faultTime).count();

        require(
            *result.recoveryMs <= maxRecoveryTimeMs,
            "Recovery exceeded "
                + std::to_string(maxRecoveryTimeMs)
                + " ms"
        );

        manager.stop();

        result.passed = true;

        recordEvent(
            result, start,
            ExperimentState::Completed,
            "All crash recovery assertions passed"
        );
    }
    catch (const std::exception& e) {
        result.passed = false;
        result.error = e.what();

        recordEvent(
            result, start,
            ExperimentState::Failed,
            result.error
        );
    }

    return result;
}

ExperimentResult
ExperimentRunner::runCpuStressExperiment(
    int maxRecoveryTimeMs
) const {
    ExperimentResult result;

    result.name = "Bounded CPU Stress";

    auto start = Clock::now();

    ProcessManager manager;
    FaultInjector injector;

    try {
        recordEvent(
            result, start,
            ExperimentState::Initializing,
            "Preparing baseline workload"
        );

        manager.startTestService();

        result.originalPid = manager.getPid();

        result.baselineCpu =
            sampleCpu(manager.getPid());

        require(
            manager.isRunning(),
            "Baseline process exited"
        );

        require(
            result.baselineCpu.has_value(),
            "Baseline CPU measurement unavailable"
        );

        recordEvent(
            result, start,
            ExperimentState::Baseline,
            "Baseline CPU measured"
        );

        manager.stop();

        recordEvent(
            result, start,
            ExperimentState::Injecting,
            "Starting bounded CPU stress workload"
        );

        injector.injectCpuStress(manager);

        DWORD stressPid = manager.getPid();

        recordEvent(
            result, start,
            ExperimentState::Observing,
            "Sampling CPU usage during stress"
        );

        result.stressCpu = sampleCpu(stressPid);

        require(
            result.stressCpu.has_value(),
            "Stress CPU measurement unavailable"
        );

        require(
            waitForExit(manager, 5000),
            "Stress workload exceeded timeout"
        );

        auto exitCode = manager.getExitCode();

        require(
            exitCode.has_value() &&
            *exitCode == 0,
            "Stress workload did not exit normally"
        );

        require(
            *result.stressCpu > *result.baselineCpu,
            "Measured CPU did not increase"
        );

        auto recoveryStart = Clock::now();

        recordEvent(
            result, start,
            ExperimentState::Recovering,
            "Restoring normal workload"
        );

        manager.startTestService();

        result.recoveredPid = manager.getPid();

        recordEvent(
            result, start,
            ExperimentState::Verifying,
            "Verifying restored workload"
        );

        auto stabilityStart = Clock::now();

        while (elapsedMs(stabilityStart) < 1000) {
            require(
                manager.isRunning(),
                "Restored process exited unexpectedly"
            );

            std::this_thread::sleep_for(
                std::chrono::milliseconds(50)
            );
        }

        require(
            manager.isRunning(),
            "Restored workload verification failed"
        );

        result.recoveryMs =
            elapsedMs(recoveryStart);

        require(
            *result.recoveryMs <= maxRecoveryTimeMs,
            "Recovery exceeded "
                + std::to_string(maxRecoveryTimeMs)
                + " ms"
        );

        manager.stop();

        result.passed = true;

        recordEvent(
            result, start,
            ExperimentState::Completed,
            "All CPU stress assertions passed"
        );
    }
    catch (const std::exception& e) {
        result.passed = false;
        result.error = e.what();

        recordEvent(
            result, start,
            ExperimentState::Failed,
            result.error
        );
    }

    return result;
}

void ExperimentRunner::printReport(
    const ExperimentResult& result
) {
    std::cout
        << "\n========================================\n"
        << "       DEVGUARD EXPERIMENT REPORT\n"
        << "========================================\n\n";

    std::cout
        << "Experiment: " << result.name << "\n"
        << "Result: "
        << (result.passed ? "PASS" : "FAIL")
        << "\n\n";

    std::cout
        << "Original PID: "
        << result.originalPid << "\n"
        << "Recovered PID: "
        << result.recoveredPid << "\n";

    if (result.detectionMs) {
        std::cout
            << "Detection latency: "
            << *result.detectionMs
            << " ms\n";
    }

    if (result.recoveryMs) {
        std::cout
            << "Recovery latency: "
            << *result.recoveryMs
            << " ms\n";
    }

    if (result.disruptionMs) {
        std::cout
            << "Disruption interval: "
            << *result.disruptionMs
            << " ms\n";
    }

    std::cout << std::fixed
              << std::setprecision(2);

    if (result.baselineCpu) {
        std::cout
            << "Baseline CPU: "
            << *result.baselineCpu
            << "%\n";
    }

    if (result.stressCpu) {
        std::cout
            << "Stress CPU: "
            << *result.stressCpu
            << "%\n";
    }

    if (!result.affectedServices.empty()) {
        std::cout
            << "\nSimulated affected dependents:\n";

        for (const auto& service :
             result.affectedServices) {
            std::cout << "- "
                      << service << "\n";
        }
    }

    std::cout
        << "\nEXPERIMENT TIMELINE\n"
        << "----------------------------------------\n";

    for (const auto& event : result.timeline) {
        std::cout
            << "[" << event.timestampMs << " ms] "
            << "[" << stateName(event.state) << "] "
            << event.message << "\n";
    }

    if (!result.error.empty()) {
        std::cout
            << "\nError: "
            << result.error << "\n";
    }

    std::cout << "\n========================================\n";
}