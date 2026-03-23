#include "gui/theme.h"

#include <FL/Fl.H>

namespace xyzedit {
namespace theme {

void apply(const std::string& name) {
    // Set shared colors
    colors::apply(name);

    // FLTK-specific
    Fl::set_color(FL_BACKGROUND_COLOR, fl_rgb(BG_PANEL));
    Fl::set_color(FL_BACKGROUND2_COLOR, fl_rgb(BG_VIEWPORT));
    Fl::set_color(FL_FOREGROUND_COLOR, fl_rgb(TEXT_PRIMARY));
    Fl::set_color(FL_SELECTION_COLOR, fl_rgb(BG_TOOLBAR));
}

}  // namespace theme
}  // namespace xyzedit
