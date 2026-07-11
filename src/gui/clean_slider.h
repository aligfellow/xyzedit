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

        int cy = Y + H / 2;
        fl_color(theme::fl_rgb(theme::BG_VIEWPORT));
        fl_rectf(X + 2, cy - 2, W - 4, 4);  // thin track

        double range = maximum() - minimum();
        int sw = std::max(18, static_cast<int>(slider_size() * (W - 4)));  // pill length
        int ph = std::min(H - 4, 12);                                      // pill height (short)

        if (range != 0.0 && active_r()) {  // default marker: a small dot on the track
            int dx = X + 2 + static_cast<int>((default_value - minimum()) / range * (W - 4 - sw)) + sw / 2;
            fl_color(theme::fl_rgb(theme::TEXT_DIM));
            fl_pie(dx - 3, cy - 3, 6, 6, 0, 360);
        }

        double v = range ? (value() - minimum()) / range : 0.0;
        int px = X + 2 + static_cast<int>(v * (W - 4 - sw));
        int py = cy - ph / 2;
        fl_color(theme::fl_rgb(active_r() ? theme::TEXT_PRIMARY : theme::TEXT_DIM));
        fl_pie(px, py, ph, ph, 0, 360);            // rounded left cap
        fl_pie(px + sw - ph, py, ph, ph, 0, 360);  // rounded right cap
        fl_rectf(px + ph / 2, py, sw - ph, ph);    // pill body
    }
};

}  // namespace xyzedit
