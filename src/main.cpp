#include <cstdio>
#include <cstring>

#include "core/help_text.h"
#include "core/paths.h"
#include "gui/app.h"

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "-h") == 0 || std::strcmp(argv[i], "--help") == 0) {
            std::puts(xyzedit::cli_help().c_str());
            return 0;
        }
    }

    std::string missing = xyzedit::first_missing_file(argc, argv);
    if (!missing.empty()) {
        std::fprintf(stderr, "xyzedit: cannot open file: %s\n", missing.c_str());
        return 1;
    }

    xyzedit::App app(argc, argv);
    return app.run();
}
