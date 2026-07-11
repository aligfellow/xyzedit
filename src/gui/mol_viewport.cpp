#include "gui/mol_viewport.h"

#include <FL/Fl.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <cmath>

#include "core/app_host.h"
#include "core/constants.h"
#include "core/elements.h"
#include "core/selection.h"
#include "core/settings.h"
#include "gui/theme.h"

namespace xyzedit {

KeyEvent fltk_key_event(int fl_key, const char* fl_text, bool ctrl) {
    KeyEvent ev;
    ev.ctrl = ctrl;
    switch (fl_key) {
        case FL_Up:    ev.special = SpecialKey::Up;    return ev;
        case FL_Down:  ev.special = SpecialKey::Down;  return ev;
        case FL_Left:  ev.special = SpecialKey::Left;  return ev;
        case FL_Right: ev.special = SpecialKey::Right; return ev;
        case FL_Enter:
        case FL_KP_Enter:  ev.special = SpecialKey::Enter;     return ev;
        case FL_BackSpace: ev.special = SpecialKey::Backspace; return ev;
        default: break;
    }
    // Use the typed text so shifted letters (e.g. 'G') and layout-correct chars are used.
    if (fl_text && static_cast<unsigned char>(fl_text[0]) >= 32 &&
        static_cast<unsigned char>(fl_text[0]) < 127)
        ev.ch = fl_text[0];
    return ev;
}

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
    // Clip to our own rectangle: atoms near the right edge would otherwise draw
    // past it into the sidebar, and a viewport-only redraw leaves that overflow
    // sitting on top of the sidebar until it repaints.
    fl_push_clip(x(), y(), w(), h());
    fl_rectf(x(), y(), w(), h(), theme::fl_rgb(theme::BG_VIEWPORT));

    if (!mol_ || mol_->empty()) {
        if (show_empty_text) {
            fl_color(theme::fl_rgb(theme::TEXT_DIM));
            fl_font(FL_HELVETICA, 14);
            fl_draw("No molecule loaded", x() + w() / 2 - 60, y() + h() / 2);
        }
        fl_pop_clip();
        return;
    }

    // pan is applied by build_scene (via pan_x/pan_y); view_cx/cy is the un-panned
    // centre, matching pick_atom - otherwise pan is double-counted and clicks miss.
    double view_cx = x() + w() / 2.0;
    double view_cy = y() + h() / 2.0;

    // Build scene using shared rendering pipeline
    RenderScene scene = build_scene(*mol_, view.rotation, view.zoom, view.pan_x, view.pan_y,
                                     view.center_x, view.center_y, view.center_z,
                                     view_cx, view_cy, selection,
                                     highlight_expendable, view.show_numbers, view.show_bonds,
                                     view.show_lengths, view.font_scale, theme::BG_VIEWPORT);

    // Only issue fl_line_style() when it actually changes — each call is an X11 GC
    // change (a round-trip over SSH), and bonds otherwise re-set the same width.
    const double outline_px = scene.outline_px;  // shared, scaled with zoom + atom size
    int cur_ls_style = 0, cur_ls_width = 0;  // matches FLTK's default (fl_line_style(0))
    auto set_ls = [&](int style, int width) {
        if (style == cur_ls_style && width == cur_ls_width) return;
        cur_ls_style = style; cur_ls_width = width;
        fl_line_style(style, width);
    };
    // Draw scene: bonds and atoms interleaved by z-depth
    for (const auto& cmd : scene.draw_order) {
        if (cmd.type == DrawCommand::BOND) {
            const auto& bd = scene.bonds[cmd.index];
            set_ls(FL_SOLID | FL_CAP_ROUND, bd.width);  // rounded ends, like the X11 build
            fl_color(bd.r, bd.g, bd.b);
            fl_line(static_cast<int>(bd.x1), static_cast<int>(bd.y1),
                    static_cast<int>(bd.x2), static_cast<int>(bd.y2));
        } else {
            const auto& ra = scene.atoms[cmd.index];
            const double R = ra.radius;
            // Integer centre, computed once. Every circle is placed symmetrically
            // around it (box = centre-r .. centre+r) so the disc, fill and outer band
            // stay exactly concentric — rounding the diameter instead drifts by ~1px.
            const int icx = static_cast<int>(std::lround(ra.sx));
            const int icy = static_cast<int>(std::lround(ra.sy));

            // Outline / selection halo: a disc under the atom fill (cheap XFillArc,
            // not a slow wide-arc stroke). Selected atoms colour it (gold, or red for
            // the hot atom) and widen it so the ring reads clearly; others get the
            // thin black outline — none at outline width 0.
            set_ls(0, 0);  // thin rims for the fl_pie fills below
            double disc_extra = outline_px;
            uint32_t disc_rgb = settings().outline_color;
            if (ra.ring_type > 0) {
                disc_rgb = (ra.ring_type == 2) ? theme::HOT_ATOM_COLOR : theme::SELECTION_COLOR;
                disc_extra = std::max(outline_px, 1.5 * scene.outline_unit_px);
            }
            if (disc_extra >= 0.5) {
                const int rr = static_cast<int>(std::lround(R + disc_extra));
                fl_color(theme::fl_rgb(disc_rgb));
                fl_pie(icx - rr, icy - rr, rr * 2, rr * 2, 0, 360);
            }

            // Highlight/base/shadow cel-shade (light from the upper-left), or flat
            // when tiny. cel_stops is element-based (H fewer). The "fast drag" modes
            // (atom_shading 2 = simple, 3 = full) drop one band while dragging to
            // halve the fill ops over SSH, restored on release.
            const bool drag_ease = (settings().atom_shading == 2 || settings().atom_shading == 3);
            const int steps = (dragging_ && drag_ease) ? ra.cel_stops - 1 : ra.cel_stops;
            if (R >= 3.0 && steps >= 2) {
                for (int k = steps; k >= 1; --k) {
                    double f = static_cast<double>(k) / steps;  // 1 = edge .. small = centre
                    auto lerp = [f](unsigned char a, unsigned char b, double t) {
                        return static_cast<unsigned char>(a + t * (static_cast<int>(b) - static_cast<int>(a)));
                    };
                    unsigned char cr, cg, cb;
                    if (f < 0.5) {                 // centre highlight -> base
                        double a = f * 2.0;
                        cr = lerp(ra.hr, ra.r, a); cg = lerp(ra.hg, ra.g, a); cb = lerp(ra.hb, ra.b, a);
                    } else {                       // base -> edge shadow
                        double a = (f - 0.5) * 2.0;
                        cr = lerp(ra.r, ra.sr, a); cg = lerp(ra.g, ra.sg, a); cb = lerp(ra.b, ra.sb, a);
                    }
                    // Band centre = atom centre nudged up-left toward the light (0 for
                    // the outermost band, so it stays concentric with the outline).
                    const int off = static_cast<int>(std::lround(-0.30 * R * (1.0 - f)));
                    const int rr = static_cast<int>(std::lround(R * f));
                    fl_color(cr, cg, cb);
                    fl_pie(icx + off - rr, icy + off - rr, rr * 2, rr * 2, 0, 360);
                }
            } else {
                const int rr = static_cast<int>(std::lround(R));
                fl_color(ra.r, ra.g, ra.b);
                fl_pie(icx - rr, icy - rr, rr * 2, rr * 2, 0, 360);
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
    // Box selection overlay
    if (box_selecting_ && !highlight_expendable) {
        const int rx = std::min(box_start_x_, box_end_x_);
        const int ry = std::min(box_start_y_, box_end_y_);
        const int rw = std::abs(box_end_x_ - box_start_x_);
        const int rh = std::abs(box_end_y_ - box_start_y_);
        fl_color(theme::fl_rgb(theme::SELECTION_COLOR));
        set_ls(FL_DASH, 1);
        fl_rect(rx, ry, rw, rh);
        set_ls(0, 0);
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

    // Read-mode HUD: frame position bottom-left plus a thin progress bar along the
    // bottom edge — persistent, unlike the status line which any warning overwrites.
    if (host_ && host_->in_read_mode()) {
        std::string hud = host_->read_hud_text();
        fl_font(FL_HELVETICA_BOLD, 12);
        fl_color(theme::fl_rgb(theme::TEXT_DIM));
        fl_draw(hud.c_str(), x() + 8, y() + h() - 10);
        if (host_->frame_idx && host_->total_frames > 1) {
            int bw = static_cast<int>((w() - 1) *
                     static_cast<double>(*host_->frame_idx) / (host_->total_frames - 1));
            fl_rectf(x(), y() + h() - 3, bw, 3, theme::fl_rgb(theme::SELECTION_COLOR));
        }
    }
    fl_pop_clip();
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
            bool was_dragging = dragging_;
            box_selecting_ = false;
            dragging_ = false;
            drag_button_ = 0;
            // A rotate/pan drag ends here without hitting the redraw paths above;
            // repaint so the reduced-detail drag frame is replaced by full shading.
            if (was_dragging) redraw();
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
            // Route view/interaction keys through the shared keymap + host dispatch, so
            // the FLTK and X11 frontends share one binding table. Keys that map to no
            // action (':' , '@', 'h', Ctrl chords) bubble up to AppWindow::handle.
            if (!host_) return 0;
            bool ctrl = (Fl::event_state() & FL_CTRL) != 0;
            KeyEvent ev = fltk_key_event(Fl::event_key(), Fl::event_text(), ctrl);
            InputAction action = map_key(ev, host_->mode);
            if (action != InputAction::NoAction) return host_->dispatch_action(action) ? 1 : 0;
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
