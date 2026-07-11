#include <cstdio>
#include <cstring>

#include "core/paths.h"
#include "x11/app.h"

static void print_help() {
    std::puts(
        "xyzedit - lightweight molecular editor (X11 mode)\n"
        "\n"
        "Usage: xyzedit [options] [file.xyz]\n"
        "\n"
        "Options:\n"
        "  -h, --help          Show this help\n"
        "  --theme dark|light  Color theme (default: dark)\n"
        "\n"
        "This is the pure X11 mode - no FLTK dependency.\n"
        "All interaction via : commands and keyboard.\n"
        "Run xyzedit -h for full command reference.\n"
    );
}

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "-h") == 0 || std::strcmp(argv[i], "--help") == 0) {
            print_help();
            return 0;
        }
    }

    std::string missing = xyzedit::first_missing_file(argc, argv);
    if (!missing.empty()) {
        std::fprintf(stderr, "xyzedit: cannot open file: %s\n", missing.c_str());
        return 1;
    }

    xyzedit::X11App app(argc, argv);
    return app.run();
}
