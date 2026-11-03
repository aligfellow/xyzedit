#pragma once

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

#include "core/commands.h"

namespace xyzedit {

struct HelpSection {
    std::string heading;
    std::vector<std::string> lines;
};

// Wrap a compact usage string to <= width chars, continuations indented by two, so
// a long usage (e.g. :o) doesn't force the whole sidebar font tiny.
inline std::vector<std::string> wrap_help(const std::string& s, std::size_t width = 17) {
    std::vector<std::string> out;
    std::string line;
    std::size_t i = 0;
    while (i < s.size()) {
        std::size_t sp = s.find(' ', i);
        std::string word = s.substr(i, sp == std::string::npos ? std::string::npos : sp - i);
        i = (sp == std::string::npos) ? s.size() : sp + 1;
        if (word.empty()) continue;
        std::string cand = line.empty() ? word : line + " " + word;
        std::size_t indent = out.empty() ? 0 : 2;
        if (indent + cand.size() > width && !line.empty()) {
            out.push_back(out.empty() ? line : "  " + line);
            line = word;
        } else {
            line = cand;
        }
    }
    if (!line.empty()) out.push_back(out.empty() ? line : "  " + line);
    if (out.empty()) out.push_back(s);
    return out;
}

// Sidebar help, generated from the command registry (grouped) plus a static
// key/mouse-gesture section. Single source of truth with the parser.
inline const std::vector<HelpSection>& help_model() {
    static const std::vector<HelpSection> model = [] {
        std::vector<HelpSection> m;
        static const char* kGroups[] = {"Geometry", "Edit", "Fragment", "File"};
        for (const char* g : kGroups) {
            HelpSection sec;
            sec.heading = g;
            for (const auto& spec : command_specs()) {
                if (spec.group != g) continue;
                for (auto& l : wrap_help(spec.usage)) sec.lines.push_back(l);
            }
            m.push_back(std::move(sec));
        }
        m.push_back({"Keys", {
            "arrows rotate", "wasd pan",
            "1 2 zoom", "3 4 font",
            "5 6 atom size", "7 8 bond width",
            "9 0 outline width",
            "+ - nudge", "g G grow/shrink",
            "n t idx/symbols",
            "b l bonds/lengths",
            "z dump xyz",
            "v read mode",
            "Enter/Bksp frame",
            "Space play, i edit",
            "@: repeat", "Ctrl+Z/Y undo",
            "Ctrl/Cmd/Super+C",
            "  copy atoms",
            "Ctrl/Cmd/Super+V",
            "  paste atoms",
            "R/Shift+L box", "L/M-drag rotate",
        }});
        return m;
    }();
    return model;
}

inline int help_total_lines() {
    int n = 0;
    for (const auto& sec : help_model()) n += 2 + static_cast<int>(sec.lines.size());
    return n;
}

inline int help_max_line_chars() {
    std::size_t max_len = 0;
    for (const auto& sec : help_model())
        for (const auto& l : sec.lines) max_len = std::max(max_len, l.size());
    return static_cast<int>(max_len);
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

// CLI help for -h/--help. The command list is generated from the command registry
// (command_help_block) so it can never fall out of sync with the parser.
inline std::string cli_help() {
    // Same alignment as command_help_block() for the non-parser extras below.
    auto extra = [](const std::string& usage, const std::string& help) {
        std::string line = "  " + usage;
        if (line.size() < 38) line.append(38 - line.size(), ' ');
        else line += "  ";
        return line + help + "\n";
    };
    return
        "xyzedit - A lightweight, vim-style molecular editor for XYZ files.\n"
        "\n"
        "Usage: xyzedit [options] [file.xyz ...]\n"
        "\n"
        "Options:\n"
        "  -h, --help    Show this help\n"
        "  -d            Dark theme (default)\n"
        "  -l            Light theme\n"
        "  -v            Open in read mode (multi-frame files and multiple files do this automatically)\n"
        "\n"
        "Commands:\n"
        + command_help_block()
        + extra(":err", "Show last optimization error")
        + extra("@:", "Repeat last command") +
        "\n"
        "Keys:\n"
        "  :         Command mode\n"
        "  Esc       Clear / cancel\n"
        "  + -       Nudge distance/angle/torsion\n"
        "  g / G     Grow / shrink selection\n"
        "  1 2       Zoom in/out\n"
        "  f         Fit view (reset zoom/rotation/pan)\n"
        "  3 4       Font size\n"
        "  5 6       Atom size\n"
        "  7 8       Bond width\n"
        "  9 0       Outline width\n"
        "  n t b l   Toggle numbers/symbols/bonds/lengths\n"
        "  v / i     Toggle read mode / back to edit\n"
        "  Ent/Bksp  Next/prev frame (read mode)\n"
        "  Space     Play/pause frames (read mode)\n"
        "  Ctrl+Z/Y  Undo/redo\n"
        "  Ctrl/Cmd/Super+C/V  Copy/paste selected atoms across files/frames\n"
        "  R-drag or Shift+L-drag  Box-select\n"
        "  L/M-drag  Rotate\n";
}

}  // namespace xyzedit
