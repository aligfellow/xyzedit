#include "gui/geom_panel.h"

#include <FL/Fl.H>

#include <cstdio>

#include "gui/theme.h"

namespace xyzedit {

static Fl_Box* make_label(int x, int y, int w, int h, const char* text) {
    auto* b = new Fl_Box(x, y, w, h, text);
    b->box(FL_FLAT_BOX);
    b->color(theme::fl_rgb(theme::BG_PANEL));
    b->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    b->labelfont(FL_COURIER);
    b->labelsize(12);
    b->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    return b;
}

static Fl_Slider* make_slider(int x, int y, int w, int h, void* panel,
                               Fl_Callback* cb) {
    auto* s = new Fl_Slider(x, y, w, h);
    s->type(FL_HOR_SLIDER);
    s->box(FL_FLAT_BOX);
    s->color(theme::fl_rgb(theme::BG_PANEL));
    s->selection_color(theme::fl_rgb(theme::SELECTION_COLOR));
    s->callback(cb, panel);
    s->when(FL_WHEN_CHANGED);
    return s;
}

static Fl_Value_Input* make_input(int x, int y, int w, int h, void* panel,
                                   Fl_Callback* cb) {
    auto* v = new Fl_Value_Input(x, y, w, h);
    v->box(FL_FLAT_BOX);
    v->color(theme::fl_rgb(theme::BG_PANEL));
    v->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    v->textfont(FL_COURIER);
    v->textsize(12);
    v->callback(cb, panel);
    v->when(FL_WHEN_ENTER_KEY);
    return v;
}

GeomPanel::GeomPanel(int x, int y, int w, int h) : Fl_Group(x, y, w, h) {
    box(FL_FLAT_BOX);
    color(theme::fl_rgb(theme::BG_PANEL));

    int cy = y + 4;
    int lx = x + 8;
    int cw = w - 16;

    title_ = make_label(lx, cy, cw, 20, "Geometry");
    title_->labelfont(FL_COURIER_BOLD);
    cy += 24;

    hint_ = make_label(lx, cy, cw, 40, "Select 2 atoms for distance\n"
                                         "3 for angle, 4 for torsion");
    hint_->labelsize(11);
    hint_->labelcolor(theme::fl_rgb(theme::TEXT_DIM));
    hint_->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_TOP);

    // Distance group
    dist_group_ = new Fl_Group(x, cy, w, 70);
    dist_group_->box(FL_NO_BOX);
    dist_label_ = make_label(lx, cy, cw, 18, "Distance");
    cy += 20;
    dist_slider_ = make_slider(lx, cy, cw - 60, 20, this, dist_slider_cb);
    dist_input_ = make_input(lx + cw - 55, cy, 55, 20, this, dist_input_cb);
    dist_input_->step(0.001);
    cy += 24;
    dist_group_->end();
    dist_group_->hide();

    // Angle group
    ang_group_ = new Fl_Group(x, cy, w, 70);
    ang_group_->box(FL_NO_BOX);
    ang_label_ = make_label(lx, cy, cw, 18, "Angle");
    cy += 20;
    ang_slider_ = make_slider(lx, cy, cw - 60, 20, this, ang_slider_cb);
    ang_input_ = make_input(lx + cw - 55, cy, 55, 20, this, ang_input_cb);
    ang_input_->step(0.1);
    cy += 24;
    ang_group_->end();
    ang_group_->hide();

    // Torsion group
    tor_group_ = new Fl_Group(x, cy, w, 70);
    tor_group_->box(FL_NO_BOX);
    tor_label_ = make_label(lx, cy, cw, 18, "Torsion");
    cy += 20;
    tor_slider_ = make_slider(lx, cy, cw - 60, 20, this, tor_slider_cb);
    tor_input_ = make_input(lx + cw - 55, cy, 55, 20, this, tor_input_cb);
    tor_input_->step(0.1);
    cy += 24;
    tor_group_->end();
    tor_group_->hide();

    // Ring warning
    ring_warn_ = make_label(lx, cy, cw, 20, "");
    ring_warn_->labelcolor(theme::fl_rgb(0xFF4444));
    ring_warn_->hide();

    end();
}

void GeomPanel::hide_all() {
    hint_->hide();
    dist_group_->hide();
    ang_group_->hide();
    tor_group_->hide();
    ring_warn_->hide();
}

void GeomPanel::update(const Molecule& mol, const std::vector<int>& selection) {
    sel_ = selection;
    hide_all();
    dragging_ = false;

    if (sel_.size() < 2 || mol.empty()) {
        hint_->show();
        redraw();
        return;
    }

    if (sel_.size() == 2) {
        int i = sel_[0], j = sel_[1];
        double d = mol.distance(i, j);

        // Check ring
        if (mol.has_bond(i, j) && mol.in_same_ring(i, j)) {
            ring_warn_->copy_label("Ring detected - break first");
            ring_warn_->show();
            // Still show distance read-only
            char buf[64];
            snprintf(buf, sizeof(buf), "Distance: %.4f A (ring)", d);
            dist_label_->copy_label(buf);
            dist_group_->show();
            dist_slider_->deactivate();
            dist_input_->deactivate();
        } else {
            char buf[64];
            snprintf(buf, sizeof(buf), "Distance (%s%d-%s%d)",
                     mol.atoms[i].symbol.c_str(), i,
                     mol.atoms[j].symbol.c_str(), j);
            dist_label_->copy_label(buf);
            dist_slider_->activate();
            dist_input_->activate();
            dist_slider_->bounds(std::max(0.5, d - 2.0), d + 2.0);
            dist_slider_->value(d);
            dist_input_->range(0.1, 10.0);
            dist_input_->value(d);
            dist_group_->show();
        }
    } else if (sel_.size() == 3) {
        int i = sel_[0], j = sel_[1], k = sel_[2];
        double a = mol.angle(i, j, k);

        char buf[64];
        snprintf(buf, sizeof(buf), "Angle (%s%d-%s%d-%s%d)",
                 mol.atoms[i].symbol.c_str(), i,
                 mol.atoms[j].symbol.c_str(), j,
                 mol.atoms[k].symbol.c_str(), k);
        ang_label_->copy_label(buf);
        ang_slider_->bounds(0.0, 180.0);
        ang_slider_->value(a);
        ang_input_->range(0.0, 180.0);
        ang_input_->value(a);
        ang_group_->show();
    } else if (sel_.size() == 4) {
        int i = sel_[0], j = sel_[1], k = sel_[2], l = sel_[3];
        double t = mol.torsion(i, j, k, l);

        char buf[64];
        snprintf(buf, sizeof(buf), "Torsion (%s%d-%s%d-%s%d-%s%d)",
                 mol.atoms[i].symbol.c_str(), i,
                 mol.atoms[j].symbol.c_str(), j,
                 mol.atoms[k].symbol.c_str(), k,
                 mol.atoms[l].symbol.c_str(), l);
        tor_label_->copy_label(buf);
        tor_slider_->bounds(-180.0, 180.0);
        tor_slider_->value(t);
        tor_input_->range(-180.0, 180.0);
        tor_input_->value(t);
        tor_group_->show();
    }

    redraw();
}

// --- Slider callbacks ---

void GeomPanel::dist_slider_cb(Fl_Widget*, void* data) {
    auto* p = static_cast<GeomPanel*>(data);
    if (p->sel_.size() < 2) return;
    if (!p->dragging_) {
        p->dragging_ = true;
        if (p->on_drag_start) p->on_drag_start();
    }
    double val = p->dist_slider_->value();
    p->dist_input_->value(val);
    if (p->on_distance) p->on_distance(p->sel_[0], p->sel_[1], val);
}

void GeomPanel::dist_input_cb(Fl_Widget*, void* data) {
    auto* p = static_cast<GeomPanel*>(data);
    if (p->sel_.size() < 2) return;
    if (p->on_drag_start) p->on_drag_start();
    double val = p->dist_input_->value();
    p->dist_slider_->value(val);
    if (p->on_distance) p->on_distance(p->sel_[0], p->sel_[1], val);
}

void GeomPanel::ang_slider_cb(Fl_Widget*, void* data) {
    auto* p = static_cast<GeomPanel*>(data);
    if (p->sel_.size() < 3) return;
    if (!p->dragging_) {
        p->dragging_ = true;
        if (p->on_drag_start) p->on_drag_start();
    }
    double val = p->ang_slider_->value();
    p->ang_input_->value(val);
    if (p->on_angle) p->on_angle(p->sel_[0], p->sel_[1], p->sel_[2], val);
}

void GeomPanel::ang_input_cb(Fl_Widget*, void* data) {
    auto* p = static_cast<GeomPanel*>(data);
    if (p->sel_.size() < 3) return;
    if (p->on_drag_start) p->on_drag_start();
    double val = p->ang_input_->value();
    p->ang_slider_->value(val);
    if (p->on_angle) p->on_angle(p->sel_[0], p->sel_[1], p->sel_[2], val);
}

void GeomPanel::tor_slider_cb(Fl_Widget*, void* data) {
    auto* p = static_cast<GeomPanel*>(data);
    if (p->sel_.size() < 4) return;
    if (!p->dragging_) {
        p->dragging_ = true;
        if (p->on_drag_start) p->on_drag_start();
    }
    double val = p->tor_slider_->value();
    p->tor_input_->value(val);
    if (p->on_torsion)
        p->on_torsion(p->sel_[0], p->sel_[1], p->sel_[2], p->sel_[3], val);
}

void GeomPanel::tor_input_cb(Fl_Widget*, void* data) {
    auto* p = static_cast<GeomPanel*>(data);
    if (p->sel_.size() < 4) return;
    if (p->on_drag_start) p->on_drag_start();
    double val = p->tor_input_->value();
    p->tor_slider_->value(val);
    if (p->on_torsion)
        p->on_torsion(p->sel_[0], p->sel_[1], p->sel_[2], p->sel_[3], val);
}

}  // namespace xyzedit
