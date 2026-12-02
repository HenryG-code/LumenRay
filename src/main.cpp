// Command-line entry point. Rendering arrives in slice 2; for now it proves the build links.
#include "lumenray/version.hpp"

#include <cstddef>
#include <iostream>
#include <span>
#include <string_view>

// Uses std::cout rather than std::println: println can throw, and an exception leaving main ends the
// program abruptly. Streams record a failed write instead of throwing.
int main(int argc, char **argv) {
    const std::span args(argv, static_cast<std::size_t>(argc));
    if (args.size() > 1 && std::string_view(args[1]) == "--version") {
        std::cout << "lumenray " << lumenray::version() << '\n';
        return 0;
    }
    std::cout << "usage: lumenray --version\n";
    return args.size() > 1 ? 2 : 0;
}
