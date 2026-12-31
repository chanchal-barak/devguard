#pragma once

#include "fault_injector.h"
#include "dependency_graph.h"

#include <string>
#include <vector>
#include <optional>

enum class ExperimentState {
    Initializing,
    Baseline,
    Injecting,
    Observing,
    Recovering,
    Verifying,
    Completed,
    Failed
};

struct ExperimentEvent {
    long long timestampMs;
    ExperimentState state;
    std::string message;
};

struct ExperimentResult {
    std::string name;

    bool passed = false;

    unsigned long originalPid = 0;
    unsigned long recoveredPid = 0;

    std::optional<long long> detectionMs;
    std::optional<long long> recoveryMs;
    std::optional<long long> disruptionMs;

    std::optional<double> baselineCpu;
    std::optional<double> stressCpu;

    std::vector<std::string> affectedServices;
    std::vector<ExperimentEvent> timeline;

    std::string error;
};

class ExperimentRunner {
public:
    ExperimentResult runCrashExperiment(
        const DependencyGraph& graph,
        const std::string& target = "backend",
        int maxRecoveryTimeMs = 5000
    ) const;

    ExperimentResult runCpuStressExperiment(
        int maxRecoveryTimeMs = 5000
    ) const;

    static void printReport(
        const ExperimentResult& result
    );
};