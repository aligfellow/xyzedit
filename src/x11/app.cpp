#include "x11/app.h"

#include <X11/keysym.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <set>
#include <unistd.h>

#include "core/colors.h"
#include "core/help_text.h"
#include "core/commands.h"
#include "core/elements.h"
#include "core/fragments.h"
#include "core/hydrogens.h"
#include "core/math3d.h"
#include "core/optimizer.h"
#include "core/paths.h"
#include "core/render.h"
#include "core/selection.h"
#include "core/xyz_io.h"
#ifdef HAS_RDKIT
#include "core/smiles.h"
#endif
#include "x11/draw.h"

namespace xyzedit {

X11App::X11App(int argc, char** argv) {
    std::string theme_name = "dark";
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "-l") == 0) theme_name = "light";
        else if (std::strcmp(argv[i], "-d") == 0) theme_name = "dark";
    }
    colors::apply(theme_name);

    // Find file arg (skip flags)
    for (int i = 1; i < argc; ++i) {
        if (argv[i][0] != '-') {
            filepath = argv[i];
            break;
        }
        // skip known flags
    }
}

X11App::~X11App() = default;

int X11App::run() {
    if (!win_.open(900, 700, "xyzedit")) {
        std::cerr << "Cannot open X11 display\n";
        return 1;
    }

    if (!filepath.empty()) open_file(filepath);
    else set_status("xyzedit - :e file to open, :help for commands");

    draw();

    XEvent ev;
    while (running_) {
        bool handled_event = false;
        while (XPending(win_.dpy()) > 0) {
            XNextEvent(win_.dpy(), &ev);
            handled_event = true;
            switch (ev.type) {
                case Expose:
                    if (ev.xexpose.count == 0) draw();
                    break;
                case ConfigureNotify:
                    win_.resize(ev.xconfigure.width, ev.xconfigure.height);
                    draw();
                    break;
                case KeyPress:
                    handle_key(ev.xkey);
                    break;
                case ButtonPress:
                    handle_button(ev.xbutton);
                    break;
                case ButtonRelease:
                    handle_release(ev.xbutton);
                    break;
                case MotionNotify:
                    // Drain motion events
                    while (XCheckTypedEvent(win_.dpy(), MotionNotify, &ev)) {}
                    handle_motion(ev.xmotion);
                    break;
            }
        }
        if (tick_optimization()) draw();
        if (!handled_event) usleep(12000);
    }

    win_.close();
    return 0;
}

void X11App::draw() {
    int W = win_.width(), H = win_.height();
    int sw = static_cast<int>(W * SIDEBAR_RATIO);
    int vw = W - sw;
    int vh = H - CMDBAR_H;
    int fh = static_cast<int>(vh * FRAG_HEIGHT_RATIO);

    // Main viewport
    auto main_scene = build_scene(mol, rotation_, zoom_, pan_x_, pan_y_,
                                   center_x_, center_y_, center_z_,
                                   vw / 2.0, vh / 2.0,
                                   selection_, false,
                                   show_numbers_, show_bonds_, show_lengths_,
                                   font_scale_, colors::BG_VIEWPORT);
    draw_scene(win_, main_scene, {0, 0, vw, vh}, colors::BG_VIEWPORT);

    if (box_selecting_) {
        const int min_x = std::clamp(std::min(box_start_x_, box_end_x_), 0, vw - 1);
        const int max_x = std::clamp(std::max(box_start_x_, box_end_x_), 0, vw - 1);
        const int min_y = std::clamp(std::min(box_start_y_, box_end_y_), 0, vh - 1);
        const int max_y = std::clamp(std::max(box_start_y_, box_end_y_), 0, vh - 1);
        if (max_x >= min_x && max_y >= min_y) {
            XSetForeground(win_.dpy(), win_.gc(), win_.rgb(colors::SELECTION_COLOR));
            XSetLineAttributes(win_.dpy(), win_.gc(), 1, LineOnOffDash, CapButt, JoinMiter);
            XDrawRectangle(win_.dpy(), win_.buf(), win_.gc(),
                           min_x, min_y, max_x - min_x, max_y - min_y);
            XSetLineAttributes(win_.dpy(), win_.gc(), 1, LineSolid, CapButt, JoinMiter);
        }
    }

    // Thin panel-colored separator between main and fragment
    int sep = 6;
    XSetForeground(win_.dpy(), win_.gc(), win_.rgb(colors::BG_PANEL));
    XFillRectangle(win_.dpy(), win_.buf(), win_.gc(), vw, 0, sep, fh);

    // Fragment area -same background as main viewport
    XSetForeground(win_.dpy(), win_.gc(), win_.rgb(colors::BG_VIEWPORT));
    XFillRectangle(win_.dpy(), win_.buf(), win_.gc(), vw + sep, 0, sw - sep, fh);

    // Help area -panel background (acts as visual separator)
    XSetForeground(win_.dpy(), win_.gc(), win_.rgb(colors::BG_PANEL));
    XFillRectangle(win_.dpy(), win_.buf(), win_.gc(), vw, fh, sw, vh - fh);

    // Fragment viewport
    if (!fragment.empty()) {
        double fcx, fcy, fcz;
        fragment.centroid(fcx, fcy, fcz);
        double max_ext = 0;
        for (auto& a : fragment.atoms) {
            double dx = a.x - fcx, dy = a.y - fcy, dz = a.z - fcz;
            double ext = std::sqrt(dx*dx + dy*dy + dz*dz);
            if (ext > max_ext) max_ext = ext;
        }
        double auto_zoom = (max_ext > 0.1) ? std::min(sw, fh) * 0.35 / max_ext : 40.0;
        double effective_frag_zoom = frag_zoom_ * auto_zoom / 40.0;

        std::vector<int> fsel;
        if (hot_atom >= 0) fsel.push_back(hot_atom);
        if (expendable_h >= 0) fsel.push_back(expendable_h);
        auto frag_scene = build_scene(fragment, frag_rotation_, effective_frag_zoom,
                                       0, 0, fcx, fcy, fcz,
                                       vw + sw / 2.0, fh / 2.0,
                                       fsel, true,
                                       true, true, false,
                                       font_scale_, colors::BG_VIEWPORT);
        draw_scene(win_, frag_scene, {vw, 0, sw, fh}, colors::BG_VIEWPORT);
    } else if (show_frag_list) {
        // Show available fragment names in a multi-column grid
        auto names = list_fragments(resolve_data_dir("data/fragments"));
        int fsz = std::clamp(sw / 18, 10, 18);
        int flh = fsz + 4;
        int avail_h = fh - 12;
        int max_rows = std::max(avail_h / flh, 1);
        int ncols = (static_cast<int>(names.size()) + max_rows - 1) / max_rows;
        if (ncols < 1) ncols = 1;
        int col_w = (sw - 16) / ncols;
        win_.set_font(fsz, false);
        XSetForeground(win_.dpy(), win_.gc(), win_.rgb(colors::TEXT_DIM));
        for (int i = 0; i < static_cast<int>(names.size()); ++i) {
            int col = i / max_rows;
            int row = i % max_rows;
            int fx = vw + 8 + col * col_w;
            int fy = fsz + 6 + row * flh;
            if (fx >= vw + sw) break;
            XDrawString(win_.dpy(), win_.buf(), win_.gc(), fx, fy,
                        names[i].c_str(), static_cast<int>(names[i].size()));
        }
    } else {
        int esz = std::clamp(sw / 16, 12, 20);
        win_.set_font(esz, false);
        XSetForeground(win_.dpy(), win_.gc(), win_.rgb(colors::TEXT_DIM));
        const char* hint = ":smi :add :f";
        XDrawString(win_.dpy(), win_.buf(), win_.gc(), vw + 8, fh / 2,
                    hint, static_cast<int>(strlen(hint)));
    }
    // Help text - uses shared layout calculation
    int help_avail_h = (H - CMDBAR_H - 4) - (fh + 4);
    auto L = compute_help_layout(sw, help_avail_h);
    int help_top = fh + L.head_sz + 4;
    int help_max_y = H - CMDBAR_H - 4;
    int base_hx = vw + 8;
    int hx = base_hx;
    int hy = help_top;
    int col = 0;

    double bg_lum = 0.299 * ((colors::BG_PANEL >> 16) & 0xFF) +
                    0.587 * ((colors::BG_PANEL >> 8) & 0xFF) +
                    0.114 * (colors::BG_PANEL & 0xFF);
    unsigned long head_col = (bg_lum > 140) ? win_.rgb(0x20, 0x20, 0x20)
                                             : win_.rgb(0xDD, 0xDD, 0xDD);
    unsigned long body_col = (bg_lum > 140) ? win_.rgb(0x44, 0x44, 0x44)
                                             : win_.rgb(0xBB, 0xBB, 0xBB);

    auto next_col = [&]() {
        if (col == 0) { col = 1; hx = base_hx + L.col_w; hy = help_top; }
    };

    for (int s = 0; s < HELP_SECTION_COUNT; ++s) {
        if (s > 0) hy += 3;
        if (hy + L.head_line_h + L.line_h > help_max_y) next_col();
        if (hy + L.head_line_h > help_max_y) continue;

        win_.set_font(L.head_sz, true);
        XSetForeground(win_.dpy(), win_.gc(), head_col);
        XDrawString(win_.dpy(), win_.buf(), win_.gc(), hx, hy,
                    HELP_SECTIONS[s].heading,
                    static_cast<int>(strlen(HELP_SECTIONS[s].heading)));
        hy += L.head_line_h;

        win_.set_font(L.body_sz, false);
        XSetForeground(win_.dpy(), win_.gc(), body_col);
        for (int j = 0; HELP_SECTIONS[s].lines[j]; ++j) {
            if (hy + L.line_h > help_max_y) next_col();
            if (hy + L.line_h > help_max_y) break;
            XDrawString(win_.dpy(), win_.buf(), win_.gc(), hx + 4, hy,
                        HELP_SECTIONS[s].lines[j],
                        static_cast<int>(strlen(HELP_SECTIONS[s].lines[j])));
            hy += L.line_h;
        }
    }

    // Command bar
    std::string left;
    if (cmd_active_) {
        left = ":" + cmd_buf_;
        left.insert(cmd_cursor_ + 1, "|");  // +1 for ':' prefix
    } else {
        left = status_text_;
    }
    draw_cmdbar(win_, {0, H - CMDBAR_H, W, CMDBAR_H}, colors::BG_STATUSBAR,
                left, info_text_, is_warning_ && !cmd_active_);

    win_.swap();
}



void X11App::update_title() {
    std::string t = "xyzedit";
    if (!filepath.empty()) {
        t += " - " + filepath;
        if (mol.modified) t += " [modified]";
    }
    XStoreName(win_.dpy(), win_.win(), t.c_str());
}

void X11App::reset_view() {
    rotation_ = Mat3::identity();
    zoom_ = 40.0;
    pan_x_ = pan_y_ = 0;
    selection_.clear();
    if (!mol.empty()) {
        mol.centroid(center_x_, center_y_, center_z_);
        double max_ext = 0;
        for (auto& a : mol.atoms) {
            double dx = a.x - center_x_, dy = a.y - center_y_, dz = a.z - center_z_;
            double ext = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (ext > max_ext) max_ext = ext;
        }
        int vw = win_.width() - static_cast<int>(win_.width() * SIDEBAR_RATIO);
        int vh = win_.height() - CMDBAR_H;
        if (max_ext > 0.1) zoom_ = std::min(vw, vh) * 0.4 / max_ext;
    }
}

void X11App::update_selection_info() {
    nudge_active_ = false;
    if (selection_.empty()) {
        info_text_.clear();
        return;
    }
    info_text_ = format_selection_compact(mol, selection_);
    set_status(format_geometry(selection_));
}

std::vector<int> X11App::current_partial_scope() const {
    return selection_;
}

void X11App::start_optimization(bool optimize_all, XtbMethod method, int charge, int mult,
                                 const std::string& opt_level) {
    handle_opt_tick();

    if (!edits_allowed()) return;
    if (mol.empty()) { set_warning("No molecule loaded"); return; }

    OptimizeOptions opts;
    opts.method = method;
    opts.opt_level = opt_level;
    opts.charge = charge;
    opts.multiplicity = mult;
    opts.optimize_all = optimize_all;
    bool fallback_full = false;
    if (!optimize_all) {
        opts.active_atoms = current_partial_scope();
        if (opts.active_atoms.empty()) { opts.optimize_all = true; fallback_full = true; }
    }

    const char* method_name = xtb_method_name(method);
    char buf[128];
    if (fallback_full || opts.optimize_all)
        snprintf(buf, sizeof(buf), "%s (%d atoms)", method_name, mol.size());
    else
        snprintf(buf, sizeof(buf), "%s (%d/%d atoms)", method_name,
                 static_cast<int>(opts.active_atoms.size()), mol.size());
    opt.status_prefix = buf;
    set_status(opt.status_prefix + " starting...");
    opt_anim_next_ = std::chrono::steady_clock::now();

    opt.start(mol, std::move(opts));
}

bool X11App::tick_optimization() {
    bool was_running = opt.running.load();
    handle_opt_tick();
    bool changed = was_running && !opt.running;  // finished this tick

    if (opt.running) {
        auto now = std::chrono::steady_clock::now();
        if (now >= opt_anim_next_) {
            opt_anim_next_ = now + std::chrono::milliseconds(180);
            static const char* spinner[] = {"|", "/", "-", "\\"};
            std::string status = opt.status_prefix + " running ";
            status += spinner[opt.anim_frame % 4];
            if (opt.last_preview_iter >= 0) {
                status += " step ";
                status += std::to_string(opt.last_preview_iter);
            }
            status += "  (Esc to cancel)";
            set_status(status);
            opt.anim_frame++;
            changed = true;
        }
    }

    return changed;
}

int X11App::pick_atom(int mx, int my) {
    int vw = win_.width() - static_cast<int>(win_.width() * SIDEBAR_RATIO);
    double vcx = vw / 2.0 + pan_x_;
    double vcy = (win_.height() - CMDBAR_H) / 2.0 + pan_y_;

    int best = -1;
    double best_z = -1e30;
    for (int i = 0; i < mol.size(); ++i) {
        auto& a = mol.atoms[i];
        Vec3 p{a.x - center_x_, a.y - center_y_, a.z - center_z_};
        Vec3 rp = rotation_ * p;
        double sx = vcx + rp.x * zoom_;
        double sy = vcy - rp.y * zoom_;
        double scale = (a.Z == 1) ? 0.12 : 0.15;
        double radius = vdw_radius(a.Z) * zoom_ * scale;
        if (radius < 5) radius = 5;
        double dx = mx - sx, dy = my - sy;
        if (dx * dx + dy * dy <= radius * radius && rp.z > best_z) {
            best_z = rp.z;
            best = i;
        }
    }
    return best;
}

std::vector<int> X11App::pick_atoms_in_rect(int x0, int y0, int x1, int y1) const {
    if (mol.empty()) return {};
    const int vw = win_.width() - static_cast<int>(win_.width() * SIDEBAR_RATIO);
    const int vh = win_.height() - CMDBAR_H;
    return pick_atoms_in_screen_rect(mol, rotation_, zoom_,
                                     center_x_, center_y_, center_z_,
                                     vw / 2.0 + pan_x_, vh / 2.0 + pan_y_,
                                     x0, y0, x1, y1);
}

// ---- Key handling ----

void X11App::handle_key(XKeyEvent& ev) {
    char text[32];
    KeySym ks;
    int len = XLookupString(&ev, text, sizeof(text), &ks, nullptr);
    bool ctrl = (ev.state & ControlMask) != 0;

    if (cmd_active_) {
        if (ks == XK_Escape) {
            cmd_active_ = false;
            cmd_buf_.clear();
        } else if (ks == XK_Return || ks == XK_KP_Enter) {
            cmd_active_ = false;
            std::string cmd = cmd_buf_;
            cmd_buf_.clear();
            if (!cmd.empty()) {
                if (cmd_history_.empty() || cmd_history_.back() != cmd)
                    cmd_history_.push_back(cmd);
                execute_command(cmd);
                draw();
            }
        } else if (ks == XK_BackSpace) {
            tab_idx_ = -1;
            if (cmd_cursor_ > 0) {
                cmd_buf_.erase(cmd_cursor_ - 1, 1);
                cmd_cursor_--;
            }
        } else if (ks == XK_Delete) {
            tab_idx_ = -1;
            if (cmd_cursor_ < static_cast<int>(cmd_buf_.size()))
                cmd_buf_.erase(cmd_cursor_, 1);
        } else if (ks == XK_Left) {
            if (cmd_cursor_ > 0) cmd_cursor_--;
        } else if (ks == XK_Right) {
            if (cmd_cursor_ < static_cast<int>(cmd_buf_.size())) cmd_cursor_++;
        } else if (ks == XK_Home) {
            cmd_cursor_ = 0;
        } else if (ks == XK_End) {
            cmd_cursor_ = static_cast<int>(cmd_buf_.size());
        } else if (ks == XK_Up) {
            if (!cmd_history_.empty()) {
                if (hist_pos_ < 0) hist_pos_ = static_cast<int>(cmd_history_.size()) - 1;
                else if (hist_pos_ > 0) --hist_pos_;
                cmd_buf_ = cmd_history_[hist_pos_];
                cmd_cursor_ = static_cast<int>(cmd_buf_.size());
            }
        } else if (ks == XK_Down) {
            if (hist_pos_ >= 0) {
                if (hist_pos_ < static_cast<int>(cmd_history_.size()) - 1) {
                    ++hist_pos_;
                    cmd_buf_ = cmd_history_[hist_pos_];
                } else {
                    hist_pos_ = -1;
                    cmd_buf_.clear();
                }
                cmd_cursor_ = static_cast<int>(cmd_buf_.size());
            }
        } else if (ks == XK_Tab) {
            // Tab completion for :f <partial>
            std::string prefix;
            size_t space_pos = cmd_buf_.find(' ');
            if (space_pos != std::string::npos) {
                std::string verb = cmd_buf_.substr(0, space_pos);
                if (verb == "f" || verb == "frag") {
                    prefix = cmd_buf_.substr(space_pos + 1);
                    auto names = list_fragments(resolve_data_dir("data/fragments"));
                    std::vector<std::string> matches;
                    for (auto& n : names)
                        if (prefix.empty() || n.substr(0, prefix.size()) == prefix)
                            matches.push_back(n);
                    if (!matches.empty()) {
                        tab_idx_ = (tab_idx_ + 1) % static_cast<int>(matches.size());
                        cmd_buf_ = verb + " " + matches[tab_idx_];
                        cmd_cursor_ = static_cast<int>(cmd_buf_.size());
                    }
                }
            }
        } else if (len == 1 && text[0] >= 32 && text[0] < 127) {
            tab_idx_ = -1;
            cmd_buf_.insert(cmd_cursor_, 1, text[0]);
            cmd_cursor_++;
        }
        draw();
        return;
    }

    // Normal mode
    double step = 0.087;  // ~5 degrees
    double pan_step = 15.0;

    if (ks == XK_Escape) {
        if (opt.running) {
            opt.cancel.store(true, std::memory_order_release);
            set_status("Cancelling optimization...");
        } else {
            selection_.clear();
            merge_pending = false;
            update_selection_info();
        }
    } else if (len == 1 && text[0] == ':') {
        cmd_active_ = true;
        cmd_cursor_ = 0;
        hist_pos_ = -1;
    } else if (ks == XK_Up)    { rotation_ = Mat3::rotation_x(-step) * rotation_; }
    else if (ks == XK_Down)  { rotation_ = Mat3::rotation_x(step) * rotation_; }
    else if (ks == XK_Left)  { rotation_ = Mat3::rotation_y(-step) * rotation_; }
    else if (ks == XK_Right) { rotation_ = Mat3::rotation_y(step) * rotation_; }
    else if (!ctrl && len == 1 && text[0] >= 32 && text[0] < 127) {
        char c = text[0];
        if (c == 'w') pan_y_ -= pan_step;
        else if (c == 'a') pan_x_ -= pan_step;
        else if (c == 's') pan_y_ += pan_step;
        else if (c == 'd') pan_x_ += pan_step;
        else if (c == 'n') { show_numbers_ = !show_numbers_; }
        else if (c == 'b') { show_bonds_ = !show_bonds_; }
        else if (c == 'l') { show_lengths_ = !show_lengths_; }
        else if (c == '[') { font_scale_ = std::max(0.5, font_scale_ - 0.1); }
        else if (c == ']') { font_scale_ = std::min(3.0, font_scale_ + 0.1); }
        else if (c == '/') { zoom_ *= 1.05; zoom_ = std::clamp(zoom_, 10.0, 300.0); }
        else if (c == '\\') { zoom_ *= 0.95; zoom_ = std::clamp(zoom_, 10.0, 300.0); }
        else if (c == 'z') {
            std::cout << mol.size() << "\n" << filepath << "\n";
            for (auto& a : mol.atoms)
                std::cout << a.symbol << "    " << a.x << "    " << a.y << "    " << a.z << "\n";
            std::cout << std::flush;
            set_status("XYZ printed to stdout");
        }
        else if (c == 'g') {
            selection_ = grow_selection(mol, selection_, 1);
            update_selection_info();
        }
        else if (c == 'G') {
            selection_ = grow_selection(mol, selection_, -1);
            update_selection_info();
        }
        else if (c == 'h') { set_status(": cmd | R/Shift+L box | L/M rotate | g/G grow/shrink | /\\ zoom | wasd pan | n b l z"); }
        else if (c == '+' || c == '-') {
            if (!edits_allowed()) { draw(); return; }
            double sign = (c == '+') ? 1.0 : -1.0;
            if (!nudge_active_) { push_undo(); nudge_active_ = true; }
            if (selection_.size() == 2) {
                double v = mol.distance(selection_[0], selection_[1]) + sign * 0.05;
                if (v > 0.3) {
                    auto r = mol.set_distance(selection_[0], selection_[1], v);
                    if (r.ok) { update_title(); set_status(format_geometry(selection_)); }
                    else set_warning(r.msg);
                }
            } else if (selection_.size() == 3) {
                double v = mol.angle(selection_[0], selection_[1], selection_[2]) + sign * 5.0;
                v = std::clamp(v, 0.5, 179.5);
                auto r = mol.set_angle(selection_[0], selection_[1], selection_[2], v);
                if (r.ok) { update_title(); set_status(format_geometry(selection_)); }
                else set_warning(r.msg);
            } else if (selection_.size() == 4) {
                double v = mol.torsion(selection_[0], selection_[1], selection_[2], selection_[3]) + sign * 5.0;
                auto r = mol.set_torsion(selection_[0], selection_[1], selection_[2], selection_[3], v);
                if (r.ok) { update_title(); set_status(format_geometry(selection_)); }
                else set_warning(r.msg);
            }
        }
    }
    if (ctrl) {
        if (ks == XK_z || ks == XK_Z) do_undo();
        else if (ks == XK_y || ks == XK_Y) do_redo();
        // No Ctrl+S -vim-style :w only
    }
    draw();
}

// ---- Mouse handling ----

bool X11App::in_frag_region(int mx, int my) const {
    int W = win_.width(), H = win_.height();
    int vw = W - static_cast<int>(W * SIDEBAR_RATIO);
    int fh = static_cast<int>((H - CMDBAR_H) * FRAG_HEIGHT_RATIO);
    return mx >= vw && my < fh;
}

void X11App::handle_button(XButtonEvent& ev) {
    bool in_frag = in_frag_region(ev.x, ev.y);
    if (ev.button == Button4) {
        if (in_frag) frag_zoom_ *= 1.1;
        else zoom_ *= 1.05;
        zoom_ = std::clamp(zoom_, 10.0, 300.0);
        frag_zoom_ = std::clamp(frag_zoom_, 10.0, 300.0);
        draw(); return;
    }
    if (ev.button == Button5) {
        if (in_frag) frag_zoom_ *= 0.9;
        else zoom_ *= 0.95;
        zoom_ = std::clamp(zoom_, 10.0, 300.0);
        frag_zoom_ = std::clamp(frag_zoom_, 10.0, 300.0);
        draw(); return;
    }
    if (ev.button == Button1 || ev.button == Button2 || ev.button == Button3) {
        drag_button_ = ev.button;
        shift_drag_ = (ev.state & ShiftMask) != 0;
        drag_x_ = ev.x;
        drag_y_ = ev.y;
        dragging_ = false;
        box_selecting_ = false;
        box_start_x_ = ev.x;
        box_start_y_ = ev.y;
        box_end_x_ = ev.x;
        box_end_y_ = ev.y;
    }
}

int X11App::pick_frag_atom(int mx, int my) {
    if (fragment.empty()) return -1;
    int W = win_.width();
    int vw = W - static_cast<int>(W * SIDEBAR_RATIO);
    int sw = W - vw;
    int fh = static_cast<int>((win_.height() - CMDBAR_H) * FRAG_HEIGHT_RATIO);

    double fcx, fcy, fcz;
    fragment.centroid(fcx, fcy, fcz);
    double max_ext = 0;
    for (auto& a : fragment.atoms) {
        double dx = a.x-fcx, dy = a.y-fcy, dz = a.z-fcz;
        double ext = std::sqrt(dx*dx+dy*dy+dz*dz);
        if (ext > max_ext) max_ext = ext;
    }
    double az = (max_ext > 0.1) ? std::min(sw, fh) * 0.35 / max_ext : 40.0;
    double efz = frag_zoom_ * az / 40.0;
    double vcx = vw + sw / 2.0, vcy = fh / 2.0;

    int best = -1;
    double best_z = -1e30;
    for (int i = 0; i < fragment.size(); ++i) {
        auto& a = fragment.atoms[i];
        Vec3 p{a.x-fcx, a.y-fcy, a.z-fcz};
        Vec3 rp = frag_rotation_ * p;
        double sx = vcx + rp.x * efz, sy = vcy - rp.y * efz;
        double scale = (a.Z == 1) ? 0.12 : 0.15;
        double radius = vdw_radius(a.Z) * efz * scale;
        if (radius < 5) radius = 5;
        double dx = mx - sx, dy = my - sy;
        if (dx*dx + dy*dy <= radius*radius && rp.z > best_z) {
            best_z = rp.z;
            best = i;
        }
    }
    return best;
}

void X11App::handle_release(XButtonEvent& ev) {
    if (static_cast<int>(ev.button) != drag_button_) return;

    const bool is_left = (drag_button_ == Button1);
    const bool was_box = (drag_button_ == Button3 || (drag_button_ == Button1 && shift_drag_));
    const bool was_dragging = dragging_;
    const bool main_view_drag = !in_frag_region(box_start_x_, box_start_y_);

    if (was_box && was_dragging && box_selecting_ && main_view_drag) {
        auto box = pick_atoms_in_rect(box_start_x_, box_start_y_, ev.x, ev.y);
        for (int idx : box) {
            if (std::find(selection_.begin(), selection_.end(), idx) == selection_.end())
                selection_.push_back(idx);
        }
        update_selection_info();
        box_selecting_ = false;
        dragging_ = false;
        drag_button_ = 0;
        draw();
        return;
    }

    box_selecting_ = false;
    dragging_ = false;
    drag_button_ = 0;

    // Only left-click (without shift) toggles atoms; ignore right-click and drags
    if (!is_left || shift_drag_ || was_dragging) return;

    // Click in fragment region -select hot atom / cycle H
    if (in_frag_region(ev.x, ev.y) && !fragment.empty()) {
        int fpicked = pick_frag_atom(ev.x, ev.y);
        if (fpicked >= 0) {
            pick_frag_hot_atom(fpicked);
            merge_pending = true;
            selection_.clear();
            char buf[64];
            if (expendable_h >= 0)
                snprintf(buf, sizeof(buf), "Hot:%s%d -H%d click target to merge",
                         fragment.atoms[hot_atom].symbol.c_str(), hot_atom, expendable_h);
            else
                snprintf(buf, sizeof(buf), "Hot:%s%d click target to merge",
                         fragment.atoms[hot_atom].symbol.c_str(), hot_atom);
            set_status(buf);
        }
        draw();
        return;
    }

    int picked = pick_atom(ev.x, ev.y);

    // Empty canvas + fragment loaded: click anywhere to place
    if (mol.empty() && !fragment.empty()) {
        if (!edits_allowed()) { draw(); return; }
        push_undo();
        mol = fragment;
        fragment = Molecule{};
        merge_pending = false;
        set_status("Placed fragment");
        return;
    }

    // Auto-merge: click atom to merge
    if (merge_pending && picked >= 0) {
        if (!edits_allowed()) { draw(); return; }
        merge_pending = false;
        if (!fragment.empty()) {
            push_undo();
            auto result = merge_fragment(mol, fragment, picked, hot_atom, expendable_h);
            if (result.ok) {
                last_merge_start = result.new_bond_start;
                last_merge_end = result.new_bond_end;
                selection_.clear();
                set_status("Merged");
            } else {
                set_warning(result.msg);
            }
        }
        draw();
        return;
    }

    // Normal selection
    if (picked >= 0) {
        auto it = std::find(selection_.begin(), selection_.end(), picked);
        if (it != selection_.end()) {
            selection_.erase(it);
        } else {
            selection_.push_back(picked);
        }
    } else {
        selection_.clear();
    }
    update_selection_info();
    draw();
}

void X11App::handle_motion(XMotionEvent& ev) {
    if (drag_button_ == 0) return;
    // Check any mouse button is still held (mask check can fail if WM grabs)
    if (!(ev.state & (Button1Mask | Button2Mask | Button3Mask))) return;

    int dx = ev.x - drag_x_;
    int dy = ev.y - drag_y_;
    if (std::abs(dx) > 2 || std::abs(dy) > 2) dragging_ = true;

    if (!dragging_) return;

    const bool want_box = (drag_button_ == Button3 || (drag_button_ == Button1 && shift_drag_));
    if (want_box && !in_frag_region(box_start_x_, box_start_y_)) {
        box_selecting_ = true;
        box_end_x_ = ev.x;
        box_end_y_ = ev.y;
        draw();
        return;
    }

    Mat3 rx = Mat3::rotation_x(dy * 0.01);
    Mat3 ry = Mat3::rotation_y(dx * 0.01);
    if (in_frag_region(drag_x_, drag_y_)) {
        frag_rotation_ = rx * ry * frag_rotation_;
    } else {
        rotation_ = rx * ry * rotation_;
    }
    drag_x_ = ev.x;
    drag_y_ = ev.y;
    draw();
}

// AppHost virtual overrides

void X11App::set_status(const std::string& s) { status_text_ = s; is_warning_ = false; }
void X11App::set_warning(const std::string& s) { status_text_ = s; is_warning_ = true; }
void X11App::redraw() {}  // no-op: X11 draws at end of event loop
void X11App::set_selection(const std::vector<int>& sel) { selection_ = sel; }
std::vector<int> X11App::get_selection() { return selection_; }
void X11App::clear_selection() { selection_.clear(); }
void X11App::quit() { running_ = false; }
void X11App::on_frame_changed() { reset_view(); }

}  // namespace xyzedit
