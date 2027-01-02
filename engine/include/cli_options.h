#pragma once

#include <string>
#include <vector>
#include <optional>

struct CliOptions {
    std::string command;

    std::vector<std::string> arguments;

    bool jsonOutput = false;

    std::optional<std::string> outputPath;
};

class CliParser {
public:
    static CliOptions parse(
        int argc,
        char* argv[]
    );
};