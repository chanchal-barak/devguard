#include "cli_options.h"

#include <stdexcept>

CliOptions CliParser::parse(
    int argc,
    char* argv[]
) {
    CliOptions options;

    if (argc < 2) {
        return options;
    }

    options.command = argv[1];

    for (int i = 2; i < argc; i++) {
        std::string argument = argv[i];

        if (argument == "--json") {
            if (options.jsonOutput) {
                throw std::runtime_error(
                    "Duplicate --json option"
                );
            }

            options.jsonOutput = true;
        }
        else if (argument == "--output") {
            if (options.outputPath.has_value()) {
                throw std::runtime_error(
                    "Duplicate --output option"
                );
            }

            if (i + 1 >= argc) {
                throw std::runtime_error(
                    "--output requires a file path"
                );
            }

            std::string path = argv[++i];

            if (path.empty() ||
                path.rfind("--", 0) == 0) {

                throw std::runtime_error(
                    "Invalid output file path"
                );
            }

            options.outputPath = path;
        }
        else if (argument.rfind("--", 0) == 0) {
            throw std::runtime_error(
                "Unknown option: " + argument
            );
        }
        else {
            options.arguments.push_back(argument);
        }
    }

    return options;
}