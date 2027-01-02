cmake_minimum_required(VERSION 3.16)

project(DevGuard VERSION 0.10.0 LANGUAGES CXX)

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
    src/process_manager.cpp
    src/fault_injector.cpp
    src/experiment_runner.cpp
    src/config_loader.cpp
    src/health_checker.cpp
    src/cli_options.cpp
    src/json_reporter.cpp
    src/machine_cli.cpp
)

add_executable(devguard_test_service
    ../tests/test_service.cpp
)

add_dependencies(
    devguard
    devguard_test_service
)

target_include_directories(
    devguard PRIVATE include
)

target_include_directories(
    devguard SYSTEM PRIVATE third_party
)

target_compile_definitions(devguard PRIVATE
    _WIN32_WINNT=0x0A00
    WIN32_LEAN_AND_MEAN
    NOMINMAX
)

target_compile_definitions(
    devguard_test_service PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
)

target_link_libraries(devguard PRIVATE
    psapi
    iphlpapi
    ws2_32
    winhttp
    Threads::Threads
)

target_link_libraries(
    devguard_test_service PRIVATE
    Threads::Threads
)

if(MINGW)
    target_compile_options(
        devguard PRIVATE
        -Wall -Wextra
    )

    target_compile_options(
        devguard_test_service PRIVATE
        -Wall -Wextra
    )
endif()