#pragma once

#include <FL/Fl.H>
#include <FL/Fl_Menu_Bar.H>
#include <FL/fl_draw.H>

#include "gui/theme.h"

namespace xyzedit {

// A menu bar that also marks which top-level item is the *active* sidebar panel
// (a gold underline + recessed fill that visually connects to the panel below) and
// highlights the item under the cursor. Items are laid out exactly as
// Fl_Menu_Bar::draw does (X starts at x()+6, each item is measure()+16 wide).
class PanelMenuBar : public Fl_Menu_Bar {
public:
    PanelMenuBar(int x, int y, int w, int h) : Fl_Menu_Bar(x, y, w, h) {}

    void set_active(int idx) {
        if (idx != active_) { active_ = idx; redraw(); }
    }

    void draw() override {
        draw_box();
        if (!menu() || !menu()->text) return;
        fl_font(textfont(), textsize());
        int X = x() + 6, idx = 0;
        for (const Fl_Menu_Item* m = menu()->first(); m->text; m = m->next(), ++idx) {
            const int W = m->measure(nullptr, this) + 16;  // matches FLTK's click layout
            if (idx == active_ || idx == hover_) {
                fl_color(theme::fl_rgb(theme::BG_PANEL));
                fl_rectf(X, y() + 2, W, h() - 2);
            }
            // Draw the label centred in the cell (FLTK's own draw left-aligns it).
            fl_color(textcolor());
            fl_draw(m->text, X, y(), W, h(), FL_ALIGN_CENTER);
            if (idx == active_) {
                fl_color(theme::fl_rgb(theme::SELECTION_COLOR));
                fl_rectf(X + 4, y() + h() - 2, W - 8, 2);
            }
            X += W;
        }
    }

    int handle(int event) override {
        if (event == FL_MOVE || event == FL_ENTER) {
            const int hv = item_at(Fl::event_x());
            if (hv != hover_) { hover_ = hv; redraw(); }
            if (event == FL_MOVE) return 1;
        } else if (event == FL_LEAVE) {
            if (hover_ != -1) { hover_ = -1; redraw(); }
        }
        return Fl_Menu_Bar::handle(event);
    }

private:
    int active_ = -1;
    int hover_ = -1;

    int item_at(int mx) const {
        if (!menu() || !menu()->text) return -1;
        fl_font(textfont(), textsize());  // measure() needs a valid font outside draw()
        int X = x() + 6, idx = 0;
        for (const Fl_Menu_Item* m = menu()->first(); m->text; m = m->next(), ++idx) {
            const int W = m->measure(nullptr, this) + 16;
            if (mx >= X && mx < X + W) return idx;
            X += W;
        }
        return -1;
    }
};

}  // namespace xyzedit
