#pragma once

#include <FL/Fl_Choice.H>
#include <FL/fl_draw.H>

#include "gui/theme.h"

namespace xyzedit {

// Fl_Choice with a flat rounded box and a small triangle, matching the buttons.
class CleanChoice : public Fl_Choice {
public:
    CleanChoice(int x, int y, int w, int h, const char* l = nullptr) : Fl_Choice(x, y, w, h, l) {}

    void draw() override {
        int X = x(), Y = y(), W = w(), H = h();
        fl_draw_box(FL_RFLAT_BOX, X, Y, W, H, color());

        const Fl_Menu_Item* m = mvalue();
        if (m && m->label()) {
            fl_color(textcolor());
            fl_font(textfont(), textsize() ? textsize() : 12);
            fl_draw(m->label(), X + 8, Y, W - 24, H, FL_ALIGN_LEFT);
        }

        int ax = X + W - 15, ay = Y + H / 2 - 1;  // down triangle
        fl_color(theme::fl_rgb(theme::TEXT_DIM));
        fl_polygon(ax, ay, ax + 8, ay, ax + 4, ay + 4);

        draw_label();  // the widget's own (top-left) label
    }
};

}  // namespace xyzedit
