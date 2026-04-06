#include "gui/mol_viewport.h"

#include <FL/Fl.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <cmath>

#include "core/elements.h"
#include "core/selection.h"
#include "gui/theme.h"

namespace xyzedit {

MolViewport::MolViewport(int x, int y, int w, int h) : Fl_Widget(x, y, w, h, "") {
    rotation_ = Mat3::identity();
}

void MolViewport::set_molecule(Molecule* mol) {
    mol_ = mol;
    reset_view();
    redraw();
}

void MolViewport::reset_view() {
    rotation_ = Mat3::identity();
    zoom_ = 40.0;
    pan_x_ = pan_y_ = 0;
    selection.clear();
    if (mol_ && !mol_->empty()) {
        mol_->centroid(center_x_, center_y_, center_z_);
        double max_extent = 0;
        for (const auto& a : mol_->atoms) {
            double dx = a.x - center_x_, dy = a.y - center_y_, dz = a.z - center_z_;
            double ext = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (ext > max_extent) max_extent = ext;
        }
        if (max_extent > 0.1) {
            double viewport_size = std::min(w(), h()) * 0.4;
            zoom_ = viewport_size / max_extent;
        }
    } else {
        center_x_ = center_y_ = center_z_ = 0;
    }
    proj_.zoom = zoom_;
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
    const double screen_cx = x() + w() / 2.0 + pan_x_;
    const double screen_cy = y() + h() / 2.0 + pan_y_;
    return pick_atoms_in_screen_rect(*mol_, rotation_, zoom_,
                                     center_x_, center_y_, center_z_,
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

    double view_cx = x() + w() / 2.0 + pan_x_;
    double view_cy = y() + h() / 2.0 + pan_y_;

    // Build scene using shared rendering pipeline
    RenderScene scene = build_scene(*mol_, rotation_, zoom_, pan_x_, pan_y_,
                                     center_x_, center_y_, center_z_,
                                     view_cx, view_cy, selection,
                                     highlight_expendable, show_numbers, show_bonds,
                                     show_lengths, font_scale, theme::BG_VIEWPORT);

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
                double ax = dy * 0.01;  // pitch
                double ay = dx * 0.01;  // yaw
                Mat3 rx = Mat3::rotation_x(ax);
                Mat3 ry = Mat3::rotation_y(ay);
                rotation_ = rx * ry * rotation_;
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
                    // Fragment viewer: never deselect, always fire callback
                    // Clicking any atom or same atom triggers hot/cycle logic
                    if (picked >= 0) {
                        selection.clear();
                        selection.push_back(picked);
                        redraw();
                    }
                    // Ignore background clicks - keep selection
                    do_callback();
                } else {
                    // Main viewport: normal selection behavior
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
            // Each scroll tick = 5% zoom change, scaled by scroll amount
            double factor = std::pow(0.95, dy);
            zoom_ *= factor;
            zoom_ = std::clamp(zoom_, 10.0, 300.0);
            redraw();
            return 1;
        }

        case FL_FOCUS:
        case FL_UNFOCUS:
            return 1;  // accept keyboard focus

        case FL_ENTER:
            take_focus();
            return 1;
        case FL_LEAVE:
            return 1;

        case FL_KEYBOARD: {
            int key = Fl::event_key();
            bool ctrl = (Fl::event_state() & FL_CTRL) != 0;
            const char* text = Fl::event_text();

            // Display toggles
            if (!ctrl && key == 'n') { show_numbers = !show_numbers; redraw(); return 1; }
            if (!ctrl && key == 'b') { show_bonds = !show_bonds; redraw(); return 1; }
            if (!ctrl && key == 'l') { show_lengths = !show_lengths; redraw(); return 1; }
            if (!ctrl && key == 'g') {
                bool shift = (Fl::event_state() & FL_SHIFT) != 0;
                if (on_key) on_key(shift ? 'G' : 'g');
                return 1;
            }
            if (!ctrl && key == 'h') { if (on_key) on_key('h'); return 1; }
            if (!ctrl && key == 'z') { if (on_key) on_key('z'); return 1; }

            // Escape -> clear selection + cancel modes
            if (key == FL_Escape) {
                clear_selection();
                if (on_key) on_key(FL_Escape);
                do_callback();
                return 1;
            }

            // Arrow keys -> rotate molecule (5 degrees per press)
            {
                double step = 0.087;  // ~5 degrees in radians
                if (key == FL_Up) {
                    rotation_ = Mat3::rotation_x(-step) * rotation_;
                    redraw(); return 1;
                }
                if (key == FL_Down) {
                    rotation_ = Mat3::rotation_x(step) * rotation_;
                    redraw(); return 1;
                }
                if (key == FL_Left) {
                    rotation_ = Mat3::rotation_y(-step) * rotation_;
                    redraw(); return 1;
                }
                if (key == FL_Right) {
                    rotation_ = Mat3::rotation_y(step) * rotation_;
                    redraw(); return 1;
                }
            }

            // WASD -> pan (translate molecule in viewport)
            if (!ctrl) {
                double pan_step = 15.0;
                if (key == 'w') { pan_y_ -= pan_step; redraw(); return 1; }
                if (key == 'a') { pan_x_ -= pan_step; redraw(); return 1; }
                if (key == 's') { pan_y_ += pan_step; redraw(); return 1; }
                if (key == 'd') { pan_x_ += pan_step; redraw(); return 1; }
            }

            // / \ zoom
            if (key == '/') { zoom_ *= 1.05; zoom_ = std::clamp(zoom_, 10.0, 300.0); redraw(); return 1; }
            if (key == '\\') { zoom_ *= 0.95; zoom_ = std::clamp(zoom_, 10.0, 300.0); redraw(); return 1; }

            // [ ] font scaling
            if (key == '[') { font_scale = std::max(0.5, font_scale - 0.1); redraw(); return 1; }
            if (key == ']') { font_scale = std::min(3.0, font_scale + 0.1); redraw(); return 1; }

            // ':' - use event_text since it's Shift+; on most keyboards
            if (text && text[0] == ':') {
                if (on_key) on_key(':');
                return 1;
            }
            // 'd' handled above as WASD pan
            // No Ctrl+S - vim-style :w only
            if (ctrl && key == 'z') { if (on_key) on_key('z' | 0x1000); return 1; }
            if (ctrl && key == 'y') { if (on_key) on_key('y' | 0x1000); return 1; }

            // +/- for geometry nudge
            if (text && text[0] == '+') { if (on_key) on_key('+'); return 1; }
            if (text && text[0] == '-') { if (on_key) on_key('-'); return 1; }
            if (key == '=' && !ctrl) { if (on_key) on_key('+'); return 1; }

            return 0;
        }

        default:
            return Fl_Widget::handle(event);
    }
}

int MolViewport::pick_atom(int mx, int my) const {
    if (!mol_) return -1;

    double cx = center_x_, cy = center_y_, cz = center_z_;

    Projection proj = proj_;
    proj.zoom = zoom_;
    proj.cx = x() + w() / 2.0 + pan_x_;
    proj.cy = y() + h() / 2.0 + pan_y_;

    int best = -1;
    double best_z = -1e30;

    for (int i = 0; i < mol_->size(); ++i) {
        const auto& a = mol_->atoms[i];
        Vec3 p{a.x - cx, a.y - cy, a.z - cz};
        Vec3 rp = rotation_ * p;
        double sx, sy;
        proj.screen_pos(rp, sx, sy);

        double radius = vdw_radius(a.Z) * zoom_ * 0.2;
        if (radius < 5) radius = 5;

        double dx = mx - sx, dy = my - sy;
        if (dx * dx + dy * dy <= radius * radius) {
            // Pick frontmost (highest z after rotation)
            if (rp.z > best_z) {
                best_z = rp.z;
                best = i;
            }
        }
    }
    return best;
}

}  // namespace xyzedit
