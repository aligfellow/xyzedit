#include <cstdio>
#include <cstring>

#include "gui/app.h"

static void print_help() {
    std::puts(
        "xyzedit - lightweight molecular editor for XYZ files\n"
        "\n"
        "Usage: xyzedit [options] [file.xyz]\n"
        "\n"
        "Options:\n"
        "  -h, --help    Show this help\n"
        "  -d            Dark theme (default)\n"
        "  -l            Light theme\n"
        "  --tui         Pure X11 mode (no FLTK)\n"
        "\n"
        "Keys:\n"
        "  :        Command mode (vim-like)\n"
        "  Esc      Clear selection / cancel\n"
        "  wasd     Pan molecule\n"
        "  arrows   Rotate molecule\n"
        "  R-drag or Shift+L-drag  Box-select atoms\n"
        "  L/M-drag Rotate molecule\n"
        "  g / G    Grow / shrink selection by bonds\n"
        "  / \\      Zoom in/out\n"
        "  scroll   Zoom\n"
        "  + -      Nudge distance/angle/torsion\n"
        "  [ ]      Decrease/increase font size\n"
        "  n b l    Toggle numbers/bonds/lengths\n"
        "  h        Show help in status bar\n"
        "  Ctrl+Z/Y Undo/redo\n"
        "\n"
        "Commands:\n"
        "  :d i j [val]      Distance (query or set)\n"
        "  :a i j k [val]    Angle\n"
        "  :t i j k l [val]  Torsion\n"
        "  :b i j            Toggle bond\n"
        "  :s i [i...]       Select atoms (also 1-5, 1,3,8)\n"
        "  :c sym [i]        Change element\n"
        "  :ah [i...]        Add hydrogen\n"
        "  :dh [i...]        Remove hydrogen\n"
        "  :del [i...]       Delete atoms\n"
        "  :add sym [i]      Add saturated atom\n"
        "  :smi SMILES       Load SMILES fragment\n"
        "  :h [i]            Set hot atom / cycle expendable H\n"
        "  :m i              Merge fragment at atom\n"
        "  :o [all] [gfn2] [c= m= l=]  Optimize (GFN-FF, loose, Esc cancel)\n"
        "  :err              Show last full error (GUI)\n"
        "  :chg i sym        Change atom element\n"
        "  :w [file]         Write XYZ\n"
        "  :e file           Open XYZ\n"
        "  :n / :p           Next/prev frame\n"
        "  :q                Quit\n"
    );
}

int main(int argc, char** argv) {
    // Check for -h/--help before creating GUI
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "-h") == 0 || std::strcmp(argv[i], "--help") == 0) {
            print_help();
            return 0;
        }
        if (std::strcmp(argv[i], "--tui") == 0) {
            std::puts("TUI/X11 mode not yet implemented. Use FLTK GUI for now.");
            return 1;
        }
    }

    xyzedit::App app(argc, argv);
    return app.run();
}
