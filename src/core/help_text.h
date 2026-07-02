#pragma once

namespace xyzedit {

struct HelpSection {
    const char* heading;
    const char* lines[12];  // null-terminated
};

inline constexpr HelpSection HELP_SECTIONS[] = {
    {"Geometry", {
        ":d i j [val]",
        "  distance",
        ":a i j k [val]",
        "  angle",
        ":t i j k l [val]",
        "  torsion",
        "+/- nudge",
        "  sel d/a/t",
        nullptr}},
    {"Edit", {
        ":b [i j]  bond",
        ":bonds  re-detect",
        ":swap sym [i]",
        "  swap element",
        ":ah / :dh [i..]",
        "  add / remove H",
        ":del [i..] | *",
        "  delete",
        ":s i.. | * | none",
        "  toggle selection",
        ":inv [c [i j]] invert",
        nullptr}},
    {"Fragment", {
        ":atom sym [i]",
        "  saturated atom",
        ":smi SMILES",
        "  fragment SMI",
        ":f name|help|clear",
        "  load XYZ lib",
        ":h [i] hot",
        ":m [i] merge",
        nullptr}},
    {"File / Optimize", {
        ":w [f] save",
        ":e f  open",
        ":q :q! :wq quit",
        ":n [N] :p [N] next/prev",
        ":j N  jump to frame",
        "@:  repeat last cmd",
        ":o [all] [gfn2]",
        "  [c=N] [m=N]",
        "  [l=tight|loose]",
        ":err  show error",
        nullptr}},
    {"Keys", {
        "R/Shift+L",
        "  box-select",
        "L/M drag  rotate",
        "g/G  grow/shrink",
        "  selection",
        "1/2 or /\\ zoom",
        "[ ] font",
        "n l  atom#/len",
        "Ctrl+Z/Y un/redo",
        nullptr}},
};

inline constexpr int HELP_SECTION_COUNT = sizeof(HELP_SECTIONS) / sizeof(HELP_SECTIONS[0]);

inline int help_total_lines() {
    int n = 0;
    for (int s = 0; s < HELP_SECTION_COUNT; ++s) {
        n += 2;
        for (int j = 0; HELP_SECTIONS[s].lines[j]; ++j) n++;
    }
    return n;
}

inline int help_max_line_chars() {
    int max_len = 0;
    for (int s = 0; s < HELP_SECTION_COUNT; ++s)
        for (int j = 0; HELP_SECTIONS[s].lines[j]; ++j) {
            int len = 0;
            for (const char* p = HELP_SECTIONS[s].lines[j]; *p; ++p) len++;
            if (len > max_len) max_len = len;
        }
    return max_len;
}

// Shared layout for both renderers (both use monospace / courier).
struct HelpLayout {
    int body_sz, head_sz, line_h, head_line_h, col_w;
};

inline HelpLayout compute_help_layout(int avail_w, int avail_h) {
    int lines_per_col = (help_total_lines() + 1) / 2;
    int col_w = (avail_w - 8) / 2;

    // Fit vertically
    int body_sz = avail_h / (lines_per_col + 2) - 1;

    // Fit horizontally (monospace: char width ~ 0.6 * font size)
    int max_chars = help_max_line_chars();
    while (body_sz > 8 && max_chars * body_sz * 6 / 10 > col_w - 8)
        body_sz--;

    if (body_sz < 8) body_sz = 8;
    if (body_sz > 14) body_sz = 14;

    int head_sz = body_sz + 1;
    return {body_sz, head_sz, body_sz + 3, head_sz + 4, col_w};
}

inline const char* CLI_HELP =
    "xyzedit - lightweight molecular editor for XYZ files\n"
    "\n"
    "Usage: xyzedit [options] [file.xyz]\n"
    "\n"
    "Options:\n"
    "  -h, --help    Show this help\n"
    "  -d            Dark theme (default)\n"
    "  -l            Light theme\n"
    "\n"
    "Commands:\n"
    "  :d i j [val]      Distance (query or set)\n"
    "  :a i j k [val]    Angle\n"
    "  :t i j k l [val]  Torsion\n"
    "  :b [i j]          Toggle bond (uses selection if no args)\n"
    "  :bonds            Re-detect all bonds from geometry (VDW thresholds)\n"
    "  :s i [i...]       Select (:s 1-5, :s *, :s none)\n"
    "  :swap sym [i]     Swap element in place\n"
    "  :ah [i...]        Add hydrogen\n"
    "  :dh [i...]        Remove hydrogen\n"
    "  :del [i...] | *   Delete atoms\n"
    "  :atom sym [i]     Generate saturated atom fragment\n"
    "  :smi SMILES       Load SMILES fragment\n"
    "  :f name|help|clear Load/list/clear XYZ fragment\n"
    "  :h [i]            Set hot atom / cycle expendable H\n"
    "  :m [i]            Merge fragment at atom\n"
    "  :inv [center [idx1 idx2]]  Invert stereocenter (auto-pick or swap given groups)\n"
    "  :o [all] [gfn2] [c=N] [m=N] [l=level]  Optimize\n"
    "  :err              Show last optimization error\n"
    "  :w [file]  :e file  Save / Open\n"
    "  :n [N] / :p [N]   Next/prev frame or file (step N, default 1)\n"
    "  :j N              Jump to frame N (1-based, within current file)\n"
    "  @:                Repeat last command\n"
    "  :q / :q! / :wq    Quit\n"
    "\n"
    "Keys:\n"
    "  :         Command mode\n"
    "  Esc       Clear / cancel\n"
    "  + -       Nudge distance/angle/torsion\n"
    "  g / G     Grow / shrink selection\n"
    "  1 2         Zoom in/out (or / \\ on US keyboards)\n"
    "  [ ]       Font size\n"
    "  n b l     Toggle numbers/bonds/lengths\n"
    "  Ctrl+Z/Y  Undo/redo\n"
    "  R-drag or Shift+L-drag  Box-select\n"
    "  L/M-drag  Rotate\n";

}  // namespace xyzedit
