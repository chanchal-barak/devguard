cmake_minimum_required(VERSION 3.16)

project(DevGuard VERSION 0.5.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Threads REQUIRED)

add_executable(devguard
    src/main.cpp
    src/process_monitor.cpp
    src/resource_monitor.cpp
    src/port_analyzer.cpp
    src/telemetry_engine.cpp
    src/dependency_graph.cpp
)

target_include_directories(devguard PRIVATE include)

target_compile_definitions(devguard PRIVATE
    _WIN32_WINNT=0x0A00
    WIN32_LEAN_AND_MEAN
    NOMINMAX
)

target_link_libraries(devguard PRIVATE
    psapi
    iphlpapi
    ws2_32
    Threads::Threads
)

if(MINGW)
    target_compile_options(devguard PRIVATE
        -Wall
        -Wextra
    )
endif()