#pragma once

#include <FL/Fl_Slider.H>
#include <FL/fl_draw.H>

#include <algorithm>

#include "gui/theme.h"

namespace xyzedit {

// A flat horizontal slider: a thin track, one grey tick at the default value,
// and a wide/short thumb. No decorative tick marks.
class CleanSlider : public Fl_Slider {
public:
    double default_value = 0.0;

    CleanSlider(int x, int y, int w, int h) : Fl_Slider(x, y, w, h) {
        type(FL_HORIZONTAL);
        box(FL_FLAT_BOX);
        slider_size(0.10);
    }

    void draw() override {
        int X = x(), Y = y(), W = w(), H = h();
        fl_rectf(X, Y, W, H, theme::fl_rgb(theme::BG_PANEL));

        int ty = Y + H / 2 - 1;
        fl_color(theme::fl_rgb(theme::BG_VIEWPORT));
        fl_rectf(X + 2, ty, W - 4, 3);  // track

        double range = maximum() - minimum();
        int sw = std::max(8, static_cast<int>(slider_size() * (W - 4)));
        if (range != 0.0) {
            int dx = X + 2 + static_cast<int>((default_value - minimum()) / range * (W - 4 - sw)) + sw / 2;
            fl_color(theme::fl_rgb(theme::TEXT_DIM));
            fl_line(dx, Y + 3, dx, Y + H - 4);  // single default tick
        }

        double v = range ? (value() - minimum()) / range : 0.0;
        int hx = X + 2 + static_cast<int>(v * (W - 4 - sw));
        fl_color(theme::fl_rgb(active_r() ? theme::TEXT_PRIMARY : theme::TEXT_DIM));
        fl_rectf(hx, Y + 2, sw, H - 4);  // thumb
    }
};

}  // namespace xyzedit
