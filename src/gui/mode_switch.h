#pragma once

#include <FL/Fl.H>
#include <FL/Fl_Widget.H>
#include <FL/fl_draw.H>

#include <algorithm>

#include "core/app_host.h"
#include "gui/theme.h"

namespace xyzedit {

// Top-right Edit|Read mode switch. The active mode is accent-marked (text +
// underline, the same language as the menu bar's active-panel marker); clicking
// the other segment switches. Reads the mode from the host at draw time, so a
// redraw is all it needs to stay in sync.
class ModeSwitch : public Fl_Widget {
public:
    ModeSwitch(int x, int y, int w, int h, AppHost* host)
        : Fl_Widget(x, y, w, h), host_(host) {}

    void draw() override {
        fl_rectf(x(), y(), w(), h(), theme::fl_rgb(theme::BG_TOOLBAR));
        fl_font(FL_HELVETICA, 13);
        const bool read = host_->in_read_mode();
        const char* labels[2] = {"Edit", "Read"};
        const bool active[2] = {!read, read};
        const int seg_w = w() / 2;
        for (int i = 0; i < 2; ++i) {
            const int sx = x() + i * seg_w;
            if (i == hover_ && !active[i]) {
                fl_color(theme::fl_rgb(theme::BG_PANEL));
                fl_rectf(sx, y() + 2, seg_w, h() - 2);
            }
            fl_color(theme::fl_rgb(active[i] ? theme::SELECTION_COLOR : theme::TEXT_PRIMARY));
            fl_draw(labels[i], sx, y(), seg_w, h(), FL_ALIGN_CENTER);
            if (active[i]) {
                fl_color(theme::fl_rgb(theme::SELECTION_COLOR));
                fl_rectf(sx + 4, y() + h() - 2, seg_w - 8, 2);
            }
        }
    }

    int handle(int event) override {
        switch (event) {
            case FL_ENTER:
            case FL_MOVE: {
                const int hv = segment_at(Fl::event_x());
                if (hv != hover_) { hover_ = hv; redraw(); }
                return 1;
            }
            case FL_LEAVE:
                if (hover_ != -1) { hover_ = -1; redraw(); }
                return 1;
            case FL_PUSH:
                if (segment_at(Fl::event_x()) == 0) host_->exit_read_mode();
                else host_->enter_read_mode();
                return 1;
            default:
                return Fl_Widget::handle(event);
        }
    }

private:
    AppHost* host_;
    int hover_ = -1;

    int segment_at(int mx) const {
        return std::clamp((mx - x()) / std::max(w() / 2, 1), 0, 1);
    }
};

}  // namespace xyzedit
