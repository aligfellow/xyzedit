#include "gui/mol_viewport.h"

#include <FL/Fl.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <cmath>

#include "core/constants.h"
#include "core/elements.h"
#include "core/selection.h"
#include "gui/theme.h"

namespace xyzedit {

MolViewport::MolViewport(int x, int y, int w, int h) : Fl_Widget(x, y, w, h, "") {}

void MolViewport::set_molecule(Molecule* mol) {
    mol_ = mol;
    reset_view();
    redraw();
}

void MolViewport::reset_view() {
    selection.clear();
    if (mol_ && !mol_->empty()) {
        view.reset(*mol_, w(), h());
    } else {
        view = ViewState{};
    }
}

void MolViewport::clear_selection() {
    selection.clear();
    redraw();
}

void MolViewport::toggle_select(int idx) {
    auto it = std::find(selection.begin(), selection.end(), idx);
    if (it != selection.end()) {
        selection.erase(it);
    } else {
        selection.push_back(idx);
    }
    redraw();
}

bool MolViewport::is_selected(int idx) const {
    return std::find(selection.begin(), selection.end(), idx) != selection.end();
}

std::vector<int> MolViewport::pick_atoms_in_rect(int x0, int y0, int x1, int y1) const {
    if (!mol_ || mol_->empty()) return {};
    const double screen_cx = x() + w() / 2.0 + view.pan_x;
    const double screen_cy = y() + h() / 2.0 + view.pan_y;
    return pick_atoms_in_screen_rect(*mol_, view.rotation, view.zoom,
                                     view.center_x, view.center_y, view.center_z,
                                     screen_cx, screen_cy,
                                     x0, y0, x1, y1);
}

void MolViewport::draw() {
    fl_rectf(x(), y(), w(), h(), theme::fl_rgb(theme::BG_VIEWPORT));

    if (!mol_ || mol_->empty()) {
        if (show_empty_text) {
            fl_color(theme::fl_rgb(theme::TEXT_DIM));
            fl_font(FL_HELVETICA, 14);
            fl_draw("No molecule loaded", x() + w() / 2 - 60, y() + h() / 2);
        }
        return;
    }

    double view_cx = x() + w() / 2.0 + view.pan_x;
    double view_cy = y() + h() / 2.0 + view.pan_y;

    // Build scene using shared rendering pipeline
    RenderScene scene = build_scene(*mol_, view.rotation, view.zoom, view.pan_x, view.pan_y,
                                     view.center_x, view.center_y, view.center_z,
                                     view_cx, view_cy, selection,
                                     highlight_expendable, view.show_numbers, view.show_bonds,
                                     view.show_lengths, view.font_scale, theme::BG_VIEWPORT);

    // Draw scene: bonds and atoms interleaved by z-depth
    bool in_bond_mode = false;
    for (const auto& cmd : scene.draw_order) {
        if (cmd.type == DrawCommand::BOND) {
            if (!in_bond_mode) { fl_line_style(FL_SOLID, 2); in_bond_mode = true; }
            const auto& bd = scene.bonds[cmd.index];
            fl_color(bd.r, bd.g, bd.b);
            fl_line(static_cast<int>(bd.x1), static_cast<int>(bd.y1),
                    static_cast<int>(bd.x2), static_cast<int>(bd.y2));
        } else {
            if (in_bond_mode) { fl_line_style(0); in_bond_mode = false; }
            const auto& ra = scene.atoms[cmd.index];

            // Atom fill + outline
            fl_color(ra.r, ra.g, ra.b);
            fl_pie(static_cast<int>(ra.sx - ra.radius), static_cast<int>(ra.sy - ra.radius),
                   static_cast<int>(ra.radius * 2), static_cast<int>(ra.radius * 2), 0, 360);
            fl_color(fl_rgb_color(0, 0, 0));
            fl_arc(static_cast<int>(ra.sx - ra.radius), static_cast<int>(ra.sy - ra.radius),
                   static_cast<int>(ra.radius * 2), static_cast<int>(ra.radius * 2), 0, 360);

            // Selection ring
            if (ra.ring_type > 0) {
                uint32_t ring_color = (ra.ring_type == 2) ? theme::HOT_ATOM_COLOR
                                                          : theme::SELECTION_COLOR;
                fl_color(theme::fl_rgb(ring_color));
                fl_arc(static_cast<int>(ra.sx - ra.radius - 2), static_cast<int>(ra.sy - ra.radius - 2),
                       static_cast<int>(ra.radius * 2 + 4), static_cast<int>(ra.radius * 2 + 4), 0, 360);
                fl_arc(static_cast<int>(ra.sx - ra.radius - 3), static_cast<int>(ra.sy - ra.radius - 3),
                       static_cast<int>(ra.radius * 2 + 6), static_cast<int>(ra.radius * 2 + 6), 0, 360);
            }

            // Atom label
            if (!ra.label.empty()) {
                fl_color(fl_rgb_color(ra.lr, ra.lg, ra.lb));
                fl_font(FL_HELVETICA_BOLD, ra.label_size);
                double tw = fl_width(ra.label.c_str());
                int th = fl_height();
                fl_draw(ra.label.c_str(),
                        static_cast<int>(ra.sx - tw / 2),
                        static_cast<int>(ra.sy + th / 4));
            }
        }
    }
    if (in_bond_mode) fl_line_style(0);

    // Box selection overlay
    if (box_selecting_ && !highlight_expendable) {
        const int rx = std::min(box_start_x_, box_end_x_);
        const int ry = std::min(box_start_y_, box_end_y_);
        const int rw = std::abs(box_end_x_ - box_start_x_);
        const int rh = std::abs(box_end_y_ - box_start_y_);
        fl_color(theme::fl_rgb(theme::SELECTION_COLOR));
        fl_line_style(FL_DASH, 1);
        fl_rect(rx, ry, rw, rh);
        fl_line_style(0);
    }

    // Bond length labels
    for (const auto& lbl : scene.labels) {
        fl_color(fl_rgb_color(lbl.r, lbl.g, lbl.b));
        fl_font(FL_HELVETICA, lbl.font_size);
        double tw = fl_width(lbl.text.c_str());
        int th = fl_height();
        fl_draw(lbl.text.c_str(),
                static_cast<int>(lbl.sx - tw / 2),
                static_cast<int>(lbl.sy + th / 4));
    }
}

int MolViewport::handle(int event) {
    switch (event) {
        case FL_PUSH: {
            drag_x_ = Fl::event_x();
            drag_y_ = Fl::event_y();
            dragging_ = false;
            drag_button_ = Fl::event_button();
            shift_drag_ = (Fl::event_state() & FL_SHIFT) != 0;
            box_selecting_ = false;
            box_start_x_ = drag_x_;
            box_start_y_ = drag_y_;
            box_end_x_ = drag_x_;
            box_end_y_ = drag_y_;
            return 1;
        }

        case FL_DRAG: {
            int dx = Fl::event_x() - drag_x_;
            int dy = Fl::event_y() - drag_y_;
            if (std::abs(dx) > 2 || std::abs(dy) > 2) dragging_ = true;

            const bool want_box = (drag_button_ == FL_RIGHT_MOUSE ||
                                   (drag_button_ == FL_LEFT_MOUSE && shift_drag_));
            if (dragging_ && want_box && !highlight_expendable) {
                box_selecting_ = true;
                box_end_x_ = Fl::event_x();
                box_end_y_ = Fl::event_y();
                redraw();
            } else if (dragging_ &&
                       ((!shift_drag_ && drag_button_ == FL_LEFT_MOUSE) ||
                        drag_button_ == FL_MIDDLE_MOUSE ||
                        (drag_button_ == FL_RIGHT_MOUSE && highlight_expendable))) {
                // Rotate molecule
                double ax = dy * constants::kMouseRotateScale;
                double ay = dx * constants::kMouseRotateScale;
                Mat3 rx = Mat3::rotation_x(ax);
                Mat3 ry = Mat3::rotation_y(ay);
                view.rotation = rx * ry * view.rotation;
                drag_x_ = Fl::event_x();
                drag_y_ = Fl::event_y();
                redraw();
            }
            return 1;
        }

        case FL_RELEASE: {
            const bool was_box = (drag_button_ == FL_RIGHT_MOUSE ||
                                  (drag_button_ == FL_LEFT_MOUSE && shift_drag_));
            if (was_box && dragging_ && box_selecting_ && !highlight_expendable) {
                auto box = pick_atoms_in_rect(box_start_x_, box_start_y_,
                                              Fl::event_x(), Fl::event_y());
                for (int idx : box) {
                    if (!is_selected(idx)) selection.push_back(idx);
                }
                box_selecting_ = false;
                dragging_ = false;
                drag_button_ = 0;
                redraw();
                do_callback();
                return 1;
            }

            if (!dragging_ && drag_button_ == FL_LEFT_MOUSE && !shift_drag_) {
                int picked = pick_atom(Fl::event_x(), Fl::event_y());
                if (highlight_expendable) {
                    if (picked >= 0) {
                        selection.clear();
                        selection.push_back(picked);
                        redraw();
                    }
                    do_callback();
                } else {
                    if (picked >= 0) {
                        if (is_selected(picked)) {
                            toggle_select(picked);
                        } else {
                            selection.push_back(picked);
                            redraw();
                        }
                    } else {
                        clear_selection();
                    }
                    do_callback();
                }
            }
            box_selecting_ = false;
            dragging_ = false;
            drag_button_ = 0;
            return 1;
        }

        case FL_MOUSEWHEEL: {
            int dy = Fl::event_dy();
            double factor = std::pow(constants::kScrollZoomOut, dy);
            view.zoom *= factor;
            view.zoom = std::clamp(view.zoom, constants::kZoomMin, constants::kZoomMax);
            redraw();
            return 1;
        }

        case FL_FOCUS:
        case FL_UNFOCUS:
            return 1;

        case FL_ENTER:
            take_focus();
            return 1;
        case FL_LEAVE:
            return 1;

        case FL_KEYBOARD: {
            int key = Fl::event_key();
            bool ctrl = (Fl::event_state() & FL_CTRL) != 0;

            // Arrow keys -> rotate molecule
            if (key == FL_Up) { view.rotation = Mat3::rotation_x(-constants::kRotationStep) * view.rotation; redraw(); return 1; }
            if (key == FL_Down) { view.rotation = Mat3::rotation_x(constants::kRotationStep) * view.rotation; redraw(); return 1; }
            if (key == FL_Left) { view.rotation = Mat3::rotation_y(-constants::kRotationStep) * view.rotation; redraw(); return 1; }
            if (key == FL_Right) { view.rotation = Mat3::rotation_y(constants::kRotationStep) * view.rotation; redraw(); return 1; }

            // WASD -> pan
            if (!ctrl) {
                if (key == 'w') { view.pan_y -= constants::kPanStep; redraw(); return 1; }
                if (key == 'a') { view.pan_x -= constants::kPanStep; redraw(); return 1; }
                if (key == 's') { view.pan_y += constants::kPanStep; redraw(); return 1; }
                if (key == 'd') { view.pan_x += constants::kPanStep; redraw(); return 1; }
            }

            // Zoom: 1/2 (layout-independent number row, primary) or / \ (US keyboards).
            // The / \ keys are unreliable on non-US layouts and can collide with +/-
            // nudge there, so the digits are the portable binding (issue #12).
            if (key == '1' || key == '/') { view.zoom *= constants::kScrollZoomIn; view.zoom = std::clamp(view.zoom, constants::kZoomMin, constants::kZoomMax); redraw(); return 1; }
            if (key == '2' || key == '\\') { view.zoom *= constants::kScrollZoomOut; view.zoom = std::clamp(view.zoom, constants::kZoomMin, constants::kZoomMax); redraw(); return 1; }

            return 0;  // let unhandled keys bubble up to AppWindow
        }

        default:
            return Fl_Widget::handle(event);
    }
}

int MolViewport::pick_atom(int mx, int my) const {
    if (!mol_) return -1;
    double screen_cx = x() + w() / 2.0 + view.pan_x;
    double screen_cy = y() + h() / 2.0 + view.pan_y;
    return view.pick_atom(*mol_, screen_cx, screen_cy, mx, my);
}

}  // namespace xyzedit
