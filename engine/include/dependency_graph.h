#pragma once

#include <string>
#include <vector>
#include <unordered_map>
#include <cstdint>

struct ServiceInfo {
    std::string name;
    uint16_t port = 0;
    std::string processName;
};

class DependencyGraph {
private:
    std::unordered_map<std::string, ServiceInfo> services;

    std::unordered_map<
        std::string,
        std::vector<std::string>
    > graph;

    std::unordered_map<
        std::string,
        std::vector<std::string>
    > reverseGraph;

    bool detectCycleDFS(
        const std::string& node,
        std::unordered_map<std::string, int>& color
    ) const;

    std::vector<std::string> traverse(
        const std::string& start,
        const std::unordered_map<
            std::string,
            std::vector<std::string>
        >& adjacency
    ) const;

public:
    void addService(const ServiceInfo& service);

    void addDependency(
        const std::string& service,
        const std::string& dependency
    );

    bool hasService(
        const std::string& name
    ) const;

    bool hasCycle() const;

    std::vector<std::string> getDependencies(
        const std::string& service
    ) const;

    std::vector<std::string> getAffectedServices(
        const std::string& failedService
    ) const;

    std::vector<std::string> getStartupOrder() const;

    std::vector<ServiceInfo> getServices() const;

    void printGraph() const;
};