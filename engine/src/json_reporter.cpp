#include "json_reporter.h"

#include <windows.h>

#include <iostream>
#include <fstream>
#include <filesystem>
#include <stdexcept>

namespace {

using Json = nlohmann::json;

template <typename T>
Json optionalValue(
    const std::optional<T>& value
) {
    if (value.has_value()) {
        return Json(*value);
    }

    return nullptr;
}

std::string toUtf8(
    const std::wstring& value
) {
    if (value.empty()) {
        return "";
    }

    int size = WideCharToMultiByte(
        CP_UTF8,
        WC_ERR_INVALID_CHARS,
        value.data(),
        static_cast<int>(value.size()),
        nullptr,
        0,
        nullptr,
        nullptr
    );

    if (size <= 0) {
        throw std::runtime_error(
            "UTF-8 conversion failed"
        );
    }

    std::string result(size, '\0');

    int converted = WideCharToMultiByte(
        CP_UTF8,
        WC_ERR_INVALID_CHARS,
        value.data(),
        static_cast<int>(value.size()),
        result.data(),
        size,
        nullptr,
        nullptr
    );

    if (converted != size) {
        throw std::runtime_error(
            "UTF-8 conversion failed"
        );
    }

    return result;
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

}

JsonReporter::Json JsonReporter::envelope(
    const std::string& command,
    bool success,
    const Json& data,
    const Json& error
) {
    return {
        {"schemaVersion", "1.0"},
        {"engineVersion", "0.10.0"},
        {"command", command},
        {"success", success},
        {"data", data},
        {"error", error}
    };
}

JsonReporter::Json JsonReporter::experiment(
    const ExperimentResult& result
) {
    Json timeline = Json::array();

    for (const auto& event : result.timeline) {
        timeline.push_back({
            {"timestampMs", event.timestampMs},
            {"state", stateName(event.state)},
            {"message", event.message}
        });
    }

    return {
        {"name", result.name},
        {"passed", result.passed},
        {"originalPid", result.originalPid},
        {"recoveredPid", result.recoveredPid},

        {"metrics", {
            {
                "detectionMs",
                optionalValue(result.detectionMs)
            },
            {
                "recoveryMs",
                optionalValue(result.recoveryMs)
            },
            {
                "disruptionMs",
                optionalValue(result.disruptionMs)
            },
            {
                "baselineCpu",
                optionalValue(result.baselineCpu)
            },
            {
                "stressCpu",
                optionalValue(result.stressCpu)
            }
        }},

        {
            "affectedServices",
            result.affectedServices
        },

        {"impactSimulated", true},

        {"timeline", timeline},

        {
            "error",
            result.error.empty()
                ? Json(nullptr)
                : Json(result.error)
        }
    };
}

JsonReporter::Json JsonReporter::health(
    const HealthResult& result
) {
    return {
        {
            "status",
            HealthChecker::statusName(
                result.status
            )
        },
        {"latencyMs", result.latencyMs},
        {
            "httpStatus",
            optionalValue(result.httpStatus)
        },
        {"message", result.message}
    };
}

JsonReporter::Json JsonReporter::graph(
    const DependencyGraph& graph
) {
    Json nodes = Json::array();
    Json edges = Json::array();

    for (const auto& service : graph.getServices()) {
        nodes.push_back({
            {"id", service.name},
            {
                "port",
                service.port == 0
                    ? Json(nullptr)
                    : Json(service.port)
            }
        });

        for (
            const auto& dependency :
            graph.getDependencies(service.name)
        ) {
            edges.push_back({
                {"source", service.name},
                {"target", dependency}
            });
        }
    }

    return {
        {"nodes", nodes},
        {"transitiveDependencies", edges},
        {"hasCycle", graph.hasCycle()}
    };
}

JsonReporter::Json JsonReporter::ports(
    const std::vector<PortInfo>& ports
) {
    Json endpoints = Json::array();

    for (const auto& port : ports) {
        endpoints.push_back({
            {"pid", port.pid},
            {"localPort", port.localPort},
            {"remotePort", port.remotePort},
            {
                "localAddress",
                toUtf8(port.localAddress)
            },
            {
                "remoteAddress",
                toUtf8(port.remoteAddress)
            },
            {
                "processName",
                toUtf8(port.processName)
            },
            {"state", toUtf8(port.state)}
        });
    }

    return {
        {"count", endpoints.size()},
        {"endpoints", endpoints}
    };
}

JsonReporter::Json JsonReporter::resources(
    const std::vector<ResourceInfo>& resources
) {
    Json processes = Json::array();

    for (const auto& resource : resources) {
        processes.push_back({
            {"pid", resource.process.pid},
            {
                "parentPid",
                resource.process.parentPid
            },
            {
                "name",
                toUtf8(resource.process.name)
            },
            {
                "threadCount",
                resource.process.threadCount
            },
            {
                "cpuPercent",
                optionalValue(resource.cpuUsage)
            },
            {
                "memoryMiB",
                optionalValue(resource.memoryMiB)
            }
        });
    }

    return {
        {"count", processes.size()},
        {"processes", processes}
    };
}

void JsonReporter::writeFile(
    const Json& document,
    const std::string& path
) {
    std::filesystem::path filePath(path);

    if (filePath.extension() != ".json") {
        throw std::runtime_error(
            "Report file must use .json extension"
        );
    }

    if (filePath.has_parent_path()) {
        std::filesystem::create_directories(
            filePath.parent_path()
        );
    }

    if (std::filesystem::exists(filePath)) {
        throw std::runtime_error(
            "Report already exists: " + path
        );
    }

    std::string content = document.dump(4);

    std::ofstream file(
        filePath,
        std::ios::binary
    );

    if (!file.is_open()) {
        throw std::runtime_error(
            "Unable to create report: " + path
        );
    }

    file << content << '\n';

    file.close();

    if (!file) {
        throw std::runtime_error(
            "Unable to write report: " + path
        );
    }
}

void JsonReporter::print(
    const Json& document
) {
    std::cout << document.dump(4) << '\n';
}