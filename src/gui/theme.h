#pragma once

#include <FL/Fl.H>
#include <string>

#include "core/colors.h"

namespace xyzedit {
namespace theme {

// Re-export from core/colors for backward compat
using namespace colors;

// Convert 0xRRGGBB to FLTK color
inline Fl_Color fl_rgb(uint32_t rgb) {
    return fl_rgb_color((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
}

// Apply theme + FLTK-specific settings
void apply(const std::string& name = "dark");

}  // namespace theme
}  // namespace xyzedit
