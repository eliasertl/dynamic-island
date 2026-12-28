#include "island/core/version.hpp"

#include <cstdio>
#include <string_view>

namespace {

void print_usage() {
    std::printf("Usage: dynamic-island-cli [--version | --help]\n"
                "\n"
                "dynamic-island %.*s\n"
                "\n"
                "Skeleton client. Commands arrive with the IPC and notification milestones.\n",
                static_cast<int>(island::core::version().size()), island::core::version().data());
}

} // namespace

int main(int argc, char** argv) {
    if (argc >= 2) {
        const std::string_view argument(argv[1]);
        if (argument == "--help" || argument == "-h") {
            print_usage();
            return 0;
        }
        if (argument == "--version" || argument == "-v" || argument == "version") {
            std::printf("dynamic-island %.*s\n", static_cast<int>(island::core::version().size()),
                        island::core::version().data());
            return 0;
        }
        std::fprintf(stderr, "Unknown argument: %.*s\n", static_cast<int>(argument.size()),
                     argument.data());
        print_usage();
        return 2;
    }
    std::printf("dynamic-island %.*s\n", static_cast<int>(island::core::version().size()),
                island::core::version().data());
    return 0;
}
