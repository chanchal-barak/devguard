cmake_minimum_required(VERSION 3.16)

project(DevGuard VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(devguard
    src/main.cpp
    src/process_monitor.cpp
    src/resource_monitor.cpp
)

target_include_directories(devguard PRIVATE include)

target_compile_definitions(devguard PRIVATE
    _WIN32_WINNT=0x0A00
)

target_link_libraries(devguard PRIVATE psapi)

if(MINGW)
    target_compile_options(devguard PRIVATE
        -Wall
        -Wextra
    )
endif()