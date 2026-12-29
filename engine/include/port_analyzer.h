#pragma once

#include <winsock2.h>
#include <windows.h>
#include <string>
#include <vector>
#include <cstdint>

struct PortInfo {
    DWORD pid;
    uint16_t localPort;
    uint16_t remotePort;
    std::wstring localAddress;
    std::wstring remoteAddress;
    std::wstring processName;
    std::wstring state;
};

class PortAnalyzer {
public:
    std::vector<PortInfo> getConnections() const;

    std::vector<PortInfo> getListeningPorts() const;

    std::vector<PortInfo> findPort(
        uint16_t port
    ) const;
};