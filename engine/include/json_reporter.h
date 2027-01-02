#pragma once

#include "port_analyzer.h"
#include "resource_monitor.h"
#include "experiment_runner.h"
#include "dependency_graph.h"
#include "health_checker.h"

#include <nlohmann/json.hpp>

#include <string>
#include <vector>

class JsonReporter {
public:
    using Json = nlohmann::json;

    static Json envelope(
        const std::string& command,
        bool success,
        const Json& data,
        const Json& error = nullptr
    );

    static Json experiment(
        const ExperimentResult& result
    );

    static Json health(
        const HealthResult& result
    );

    static Json graph(
        const DependencyGraph& graph
    );

    static Json ports(
        const std::vector<PortInfo>& ports
    );

    static Json resources(
        const std::vector<ResourceInfo>& resources
    );

    static void writeFile(
        const Json& document,
        const std::string& path
    );

    static void print(
        const Json& document
    );
};