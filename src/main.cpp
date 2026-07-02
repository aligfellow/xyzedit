#include <cstdio>
#include <cstring>

#include "core/help_text.h"
#include "gui/app.h"

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "-h") == 0 || std::strcmp(argv[i], "--help") == 0) {
            std::puts(xyzedit::cli_help().c_str());
            return 0;
        }
    }

    xyzedit::App app(argc, argv);
    return app.run();
}
