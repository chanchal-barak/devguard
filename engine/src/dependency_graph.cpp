#include "dependency_graph.h"

#include <iostream>
#include <queue>
#include <unordered_set>
#include <algorithm>
#include <stdexcept>
#include <functional>

void DependencyGraph::addService(
    const ServiceInfo& service
) {
    if (service.name.empty()) {
        throw std::invalid_argument(
            "Service name cannot be empty"
        );
    }

    if (hasService(service.name)) {
        throw std::invalid_argument(
            "Duplicate service: " + service.name
        );
    }

    services.emplace(service.name, service);
    graph[service.name];
    reverseGraph[service.name];
}

bool DependencyGraph::hasService(
    const std::string& name
) const {
    return services.find(name) != services.end();
}

void DependencyGraph::addDependency(
    const std::string& service,
    const std::string& dependency
) {
    if (!hasService(service) ||
        !hasService(dependency)) {
        throw std::invalid_argument(
            "Unknown service in dependency"
        );
    }

    auto& edges = graph.at(service);

    if (std::find(
            edges.begin(),
            edges.end(),
            dependency
        ) != edges.end()) {
        return;
    }

    edges.push_back(dependency);
    reverseGraph.at(dependency).push_back(service);
}

std::vector<std::string>
DependencyGraph::traverse(
    const std::string& start,
    const std::unordered_map<
        std::string,
        std::vector<std::string>
    >& adjacency
) const {
    if (!hasService(start)) {
        throw std::invalid_argument(
            "Unknown service: " + start
        );
    }

    std::vector<std::string> result;
    std::unordered_set<std::string> visited;
    std::queue<std::string> q;

    q.push(start);
    visited.insert(start);

    while (!q.empty()) {
        std::string node = q.front();
        q.pop();

        for (const auto& next : adjacency.at(node)) {
            if (visited.insert(next).second) {
                result.push_back(next);
                q.push(next);
            }
        }
    }

    return result;
}

std::vector<std::string>
DependencyGraph::getDependencies(
    const std::string& service
) const {
    return traverse(service, graph);
}

std::vector<std::string>
DependencyGraph::getAffectedServices(
    const std::string& failedService
) const {
    return traverse(failedService, reverseGraph);
}

bool DependencyGraph::detectCycleDFS(
    const std::string& node,
    std::unordered_map<std::string, int>& color
) const {
    color[node] = 1;

    for (const auto& next : graph.at(node)) {
        if (color[next] == 1) {
            return true;
        }

        if (color[next] == 0 &&
            detectCycleDFS(next, color)) {
            return true;
        }
    }

    color[node] = 2;

    return false;
}

bool DependencyGraph::hasCycle() const {
    std::unordered_map<std::string, int> color;

    for (const auto& entry : services) {
        color[entry.first] = 0;
    }

    for (const auto& entry : services) {
        const auto& name = entry.first;

        if (color[name] == 0 &&
            detectCycleDFS(name, color)) {
            return true;
        }
    }

    return false;
}

std::vector<std::string>
DependencyGraph::getStartupOrder() const {
    std::unordered_map<std::string, int> indegree;

    std::priority_queue<
        std::string,
        std::vector<std::string>,
        std::greater<std::string>
    > q;

    for (const auto& entry : services) {
        const auto& name = entry.first;

        indegree[name] =
            static_cast<int>(graph.at(name).size());

        if (indegree[name] == 0) {
            q.push(name);
        }
    }

    std::vector<std::string> order;

    while (!q.empty()) {
        std::string node = q.top();
        q.pop();

        order.push_back(node);

        for (const auto& dependent :
             reverseGraph.at(node)) {

            indegree[dependent]--;

            if (indegree[dependent] == 0) {
                q.push(dependent);
            }
        }
    }

    if (order.size() != services.size()) {
        throw std::runtime_error(
            "Circular dependency detected"
        );
    }

    return order;
}

std::vector<ServiceInfo>
DependencyGraph::getServices() const {
    std::vector<ServiceInfo> result;

    for (const auto& entry : services) {
        result.push_back(entry.second);
    }

    std::sort(
        result.begin(),
        result.end(),
        [](const auto& a, const auto& b) {
            return a.name < b.name;
        }
    );

    return result;
}

void DependencyGraph::printGraph() const {
    std::cout
        << "\n========================================\n"
        << "       DEVGUARD DEPENDENCY GRAPH\n"
        << "========================================\n\n";

    for (const auto& service : getServices()) {
        std::cout << service.name << " -> ";

        const auto& dependencies =
            graph.at(service.name);

        if (dependencies.empty()) {
            std::cout << "No dependencies";
        } else {
            for (std::size_t i = 0;
                 i < dependencies.size(); i++) {

                if (i > 0) {
                    std::cout << ", ";
                }

                std::cout << dependencies[i];
            }
        }

        std::cout << "\n";
    }

    std::cout << "\nTotal services: "
              << services.size() << "\n";
}