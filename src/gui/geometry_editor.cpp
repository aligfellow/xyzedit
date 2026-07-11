#include "gui/geometry_editor.h"

#include <algorithm>
#include <string>

#include "core/app_host.h"
#include "gui/clean_slider.h"
#include "gui/theme.h"

namespace xyzedit {

GeometryEditor::GeometryEditor(int x, int y, int w, int h, AppHost* host)
    : Fl_Group(x, y, w, h), host_(host) {
    box(FL_FLAT_BOX);
    color(theme::fl_rgb(theme::BG_TOOLBAR));

    label_ = new Fl_Box(0, 0, 10, 10, "");
    label_->box(FL_FLAT_BOX);
    label_->color(theme::fl_rgb(theme::BG_TOOLBAR));
    label_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    label_->labelfont(FL_COURIER);
    label_->labelsize(11);
    label_->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);

    slider_ = new CleanSlider(0, 0, 10, 10);
    slider_->callback(slider_cb, this);

    input_ = new CleanValueInput(0, 0, 10, 10);
    input_->dp = 3;  // distances/angles to 3 dp, not FLTK's float noise
    input_->box(FL_FLAT_BOX);
    input_->color(theme::fl_rgb(theme::BG_VIEWPORT));
    input_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    input_->textsize(11);
    input_->callback(input_cb, this);
    input_->when(FL_WHEN_ENTER_KEY | FL_WHEN_RELEASE);

    end();
    layout_children();
    set_target({});  // start in the dimmed empty state
}

void GeometryEditor::set_target(const std::vector<int>& sel) {
    sel_ = sel;
    valid_ = sel.size() >= 2 && sel.size() <= 4;
    if (!valid_) {
        // Permanent row, dimmed empty state — the sidebar never jumps when the
        // selection changes; select 2-4 atoms and the same row comes alive.
        label_->copy_label("d a t");
        label_->labelcolor(theme::fl_rgb(theme::TEXT_DIM));
        slider_->deactivate();
        slider_->bounds(0, 1);
        slider_->value(0);
        input_->deactivate();
        input_->input.value("");
        layout_children();  // label width follows the text
        redraw();
        return;
    }
    label_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    slider_->activate();
    input_->activate();
    double val = 0.0;
    const char* pfx = "";
    if (sel.size() == 2) {
        val = host_->mol.distance(sel[0], sel[1]);
        slider_->bounds(std::max(0.4, val - 1.0), val + 1.0);  // tight range -> fine control
        pfx = "d";
    } else if (sel.size() == 3) {
        val = host_->mol.angle(sel[0], sel[1], sel[2]); slider_->bounds(0.0, 180.0); pfx = "a";
    } else if (sel.size() == 4) {
        val = host_->mol.torsion(sel[0], sel[1], sel[2], sel[3]); slider_->bounds(-180.0, 180.0); pfx = "t";
    } else return;

    std::string lbl = pfx;
    for (int i : sel) lbl += " " + std::to_string(i);
    label_->copy_label(lbl.c_str());
    layout_children();  // label width follows the text
    static_cast<CleanSlider*>(slider_)->default_value = val;  // tick at the starting value
    slider_->value(val);
    input_->value(val);
    redraw();
}

void GeometryEditor::apply(double value) {
    if (sel_.size() < 2 || sel_.size() > 4) return;
    // Same coalesced-undo path as the +/- nudge keybind (one undo per drag), rather
    // than a per-tick :d/:a/:t command that each pushes undo.
    host_->set_geometry(sel_, value);
}

void GeometryEditor::slider_cb(Fl_Widget*, void* data) {
    auto* g = static_cast<GeometryEditor*>(data);
    if (g->sel_.size() < 2 || g->sel_.size() > 4) {
        g->host_->set_warning("Select 2-4 atoms to edit a distance/angle/torsion");
        return;
    }
    g->input_->value(g->slider_->value());
    g->apply(g->slider_->value());
}

void GeometryEditor::input_cb(Fl_Widget*, void* data) {
    auto* g = static_cast<GeometryEditor*>(data);
    if (g->sel_.size() < 2 || g->sel_.size() > 4) {
        g->host_->set_warning("Select 2-4 atoms to edit a distance/angle/torsion");
        return;
    }
    g->slider_->value(g->input_->value());
    g->apply(g->input_->value());
}

void GeometryEditor::resize(int x, int y, int w, int h) {
    Fl_Group::resize(x, y, w, h);
    layout_children();
}

void GeometryEditor::layout_children() {
    int gx = x() + 4, gy = y() + 3, gw = w() - 8, gh = h() - 6;
    // Label sized to its text so the full atom list shows (t 12 13 14 15);
    // the slider takes what remains, but always keeps at least half the row.
    fl_font(FL_COURIER, 11);
    int lw = std::clamp(static_cast<int>(fl_width(label_->label() ? label_->label() : "")) + 10,
                        44, gw / 2);
    int iw = 58, gap = 4;  // wide enough for a negative torsion (-157.378)
    label_->resize(gx, gy, lw, gh);
    input_->resize(gx + gw - iw, gy, iw, gh);
    slider_->resize(gx + lw + gap, gy, gw - lw - iw - 2 * gap, gh);
}

void GeometryEditor::retheme() {
    color(theme::fl_rgb(theme::BG_TOOLBAR));
    label_->color(theme::fl_rgb(theme::BG_TOOLBAR));
    label_->labelcolor(theme::fl_rgb(valid_ ? theme::TEXT_PRIMARY : theme::TEXT_DIM));
    slider_->color(theme::fl_rgb(theme::BG_VIEWPORT));
    slider_->selection_color(theme::fl_rgb(theme::TEXT_DIM));
    input_->color(theme::fl_rgb(theme::BG_VIEWPORT));
    input_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    redraw();
}

}  // namespace xyzedit
