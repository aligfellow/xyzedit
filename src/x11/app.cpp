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
#include "core/constants.h"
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
#include "core/settings.h"
#include "core/xyz_io.h"
#ifdef HAS_RDKIT
#include "core/smiles.h"
#endif
#include "x11/draw.h"

namespace xyzedit {

// Translate an X11 key event into the toolkit-neutral KeyEvent used by map_key.
static KeyEvent x11_key_event(KeySym ks, const char* text, int len, bool ctrl) {
    KeyEvent ev;
    ev.ctrl = ctrl;
    switch (ks) {
        case XK_Up:    ev.special = SpecialKey::Up;    return ev;
        case XK_Down:  ev.special = SpecialKey::Down;  return ev;
        case XK_Left:  ev.special = SpecialKey::Left;  return ev;
        case XK_Right: ev.special = SpecialKey::Right; return ev;
        case XK_Return:
        case XK_KP_Enter:  ev.special = SpecialKey::Enter;     return ev;
        case XK_BackSpace: ev.special = SpecialKey::Backspace; return ev;
        default: break;
    }
    if (len == 1 && static_cast<unsigned char>(text[0]) >= 32 &&
        static_cast<unsigned char>(text[0]) < 127)
        ev.ch = text[0];
    return ev;
}

X11App::X11App(int argc, char** argv) {
    load_settings();
    colors::load_custom_themes();  // ~/.config/xyzedit/themes/*.theme
    load_element_overrides();      // ~/.config/xyzedit/elements
    std::string theme_name = settings().theme;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "-l") == 0) theme_name = "light";
        else if (std::strcmp(argv[i], "-d") == 0) theme_name = "dark";
        else if (std::strcmp(argv[i], "-v") == 0) start_read_ = true;
    }
    settings().theme = theme_name;
    colors::apply(theme_name);

    // Collect all file args (skip flags) so :n/Enter cross files like the FLTK build
    for (int i = 1; i < argc; ++i) {
        if (argv[i][0] == '-') continue;
        input_files.emplace_back(argv[i]);
    }
    if (!input_files.empty()) {
        file_idx = 0;
        filepath = input_files[0];
    }
}

X11App::~X11App() = default;  // X11 only reads the config; edit it by hand to persist

int X11App::run() {
    if (!win_.open(900, 700, "xyzedit")) {
        std::cerr << "Cannot open X11 display\n";
        return 1;
    }

    if (!filepath.empty()) open_file(filepath);
    else set_status("xyzedit - :e file to open, :help for commands");
    // -v, or several files to flip through, start read-only (see gui/app.cpp).
    if (start_read_ || input_files.size() > 1) enter_read_mode();

    draw();

    appearance_mtime_ = colors::appearance_mtime();
    auto last_watch = std::chrono::steady_clock::now();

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

        auto now = std::chrono::steady_clock::now();

        // Playback clock: reassign the deadline from `now` (never +=) so a slow
        // SSH link drops frames instead of bursting to catch up.
        if (playing && now >= play_next_) {
            play_next_ = now + std::chrono::milliseconds(
                                   static_cast<int>(play_interval_s() * 1000));
            play_tick();
            draw();
        }

        // ~1s appearance-file watch: re-apply theme/element edits live.
        if (std::chrono::duration_cast<std::chrono::milliseconds>(now - last_watch).count() >= 1000) {
            last_watch = now;
            long long m = colors::appearance_mtime();
            if (m != appearance_mtime_) {
                appearance_mtime_ = m;
                colors::load_custom_themes();
                load_element_overrides();
                colors::apply(settings().theme);
                draw();
            }
        }
        if (!handled_event) usleep(12000);
    }

    win_.close();
    return 0;
}

int X11App::sidebar_w() const {
    return sidebar_visible ? static_cast<int>(win_.width() * SIDEBAR_RATIO) : 0;
}

// Scene + box overlay + HUD into the back buffer (no chrome, no swap).
void X11App::draw_viewport(int vw, int vh) {
    auto main_scene = build_scene(mol, view_.rotation, view_.zoom, view_.pan_x, view_.pan_y,
                                   view_.center_x, view_.center_y, view_.center_z,
                                   vw / 2.0, vh / 2.0,
                                   selection_, false,
                                   view_.show_numbers, view_.show_symbols, view_.show_bonds,
                                   view_.show_lengths, view_.font_scale, colors::BG_VIEWPORT);
    draw_scene(win_, main_scene, {0, 0, vw, vh}, colors::BG_VIEWPORT);
    draw_box_selection(vw, vh);

    // Read-mode HUD: frame position + thin progress bar along the viewport bottom.
    if (in_read_mode() && !mol.empty()) {
        std::string hud = read_hud_text();
        win_.set_font(12, true);
        XSetForeground(win_.dpy(), win_.gc(), win_.rgb(colors::TEXT_DIM));
        XDrawString(win_.dpy(), win_.buf(), win_.gc(), 8, vh - 8,
                    hud.c_str(), static_cast<int>(hud.size()));
        int bw = read_hud_progress(vw - 1);
        if (bw > 0) {
            XSetForeground(win_.dpy(), win_.gc(), win_.rgb(colors::SELECTION_COLOR));
            XFillRectangle(win_.dpy(), win_.buf(), win_.gc(), 0, vh - 3, bw, 3);
        }
    }
}

void X11App::draw() {
    int W = win_.width(), H = win_.height();
    int sw = sidebar_w();
    int vw = W - sw;
    int vh = H - CMDBAR_H;
    int fh = static_cast<int>(vh * FRAG_HEIGHT_RATIO);

    draw_viewport(vw, vh);

    // Sidebar (skipped entirely while hidden — the viewport owns the full width)
    if (sw > 0) {
        draw_sidebar_backgrounds(vw, sw, fh, vh);
        draw_fragment_panel(vw, sw, fh);
        draw_help_panel(vw, sw, fh, vh);
    }

    draw_command_bar();
    win_.swap();
}

// Drag-rotate hot path: the chrome is untouched, so repaint and copy only the
// molecule view — on large molecules the sidebar/help redraw and the full-window
// copy were pure per-motion-event waste over SSH.
void X11App::redraw_viewport() {
    int vw = win_.width() - sidebar_w();
    int vh = win_.height() - CMDBAR_H;
    draw_viewport(vw, vh);
    win_.swap(0, 0, vw, vh);
}

// Typing hot path: a command-bar keystroke repaints only the bar, not the scene.
void X11App::redraw_cmdbar() {
    draw_command_bar();
    win_.swap(0, win_.height() - CMDBAR_H, win_.width(), CMDBAR_H);
}

void X11App::draw_box_selection(int vw, int vh) {
    if (!box_selecting_) return;
    const int min_x = std::clamp(std::min(box_start_x_, box_end_x_), 0, vw - 1);
    const int max_x = std::clamp(std::max(box_start_x_, box_end_x_), 0, vw - 1);
    const int min_y = std::clamp(std::min(box_start_y_, box_end_y_), 0, vh - 1);
    const int max_y = std::clamp(std::max(box_start_y_, box_end_y_), 0, vh - 1);
    if (max_x < min_x || max_y < min_y) return;
    XSetForeground(win_.dpy(), win_.gc(), win_.rgb(colors::SELECTION_COLOR));
    XSetLineAttributes(win_.dpy(), win_.gc(), 1, LineOnOffDash, CapButt, JoinMiter);
    XDrawRectangle(win_.dpy(), win_.buf(), win_.gc(),
                   min_x, min_y, max_x - min_x, max_y - min_y);
    XSetLineAttributes(win_.dpy(), win_.gc(), 1, LineSolid, CapButt, JoinMiter);
}

void X11App::draw_sidebar_backgrounds(int vw, int sw, int fh, int vh) {
    constexpr int sep = 6;
    XSetForeground(win_.dpy(), win_.gc(), win_.rgb(colors::BG_PANEL));
    XFillRectangle(win_.dpy(), win_.buf(), win_.gc(), vw, 0, sep, fh);

    XSetForeground(win_.dpy(), win_.gc(), win_.rgb(colors::BG_VIEWPORT));
    XFillRectangle(win_.dpy(), win_.buf(), win_.gc(), vw + sep, 0, sw - sep, fh);

    XSetForeground(win_.dpy(), win_.gc(), win_.rgb(colors::BG_PANEL));
    XFillRectangle(win_.dpy(), win_.buf(), win_.gc(), vw, fh, sw, vh - fh);
}

void X11App::draw_fragment_panel(int vw, int sw, int fh) {
    // Swap mode previews a single atom of the target element; merge mode shows the
    // loaded fragment. Mirrors the FLTK fragment panel so both frontends match.
    Molecule swap_atom;
    const Molecule* shown = nullptr;
    std::vector<int> fsel;
    if (swap_pending) {
        swap_atom = swap_preview();
        if (!swap_atom.empty()) { shown = &swap_atom; fsel.push_back(0); }
    } else if (!fragment.empty()) {
        shown = &fragment;
        if (hot_atom) fsel.push_back(*hot_atom);
        if (expendable_h) fsel.push_back(*expendable_h);
    }

    if (shown) {
        double fcx, fcy, fcz;
        shown->centroid(fcx, fcy, fcz);
        double max_ext = 0;
        for (auto& a : shown->atoms) {
            double dx = a.x - fcx, dy = a.y - fcy, dz = a.z - fcz;
            double ext = std::sqrt(dx*dx + dy*dy + dz*dz);
            if (ext > max_ext) max_ext = ext;
        }
        double auto_zoom = (max_ext > 0.1)
            ? std::min(sw, fh) * constants::kFragAutoZoomMargin / max_ext
            : constants::kDefaultZoom;
        double effective_frag_zoom = frag_view_.zoom * auto_zoom / constants::kDefaultZoom;

        auto frag_scene = build_scene(*shown, frag_view_.rotation, effective_frag_zoom,
                                       0, 0, fcx, fcy, fcz,
                                       vw + sw / 2.0, fh / 2.0,
                                       fsel, true,
                                       true, false, true, false,
                                       view_.font_scale, colors::BG_VIEWPORT);
        draw_scene(win_, frag_scene, {vw, 0, sw, fh}, colors::BG_VIEWPORT);

        // Mode banner across the top of the panel.
        win_.set_font(11, true);
        XSetForeground(win_.dpy(), win_.gc(), win_.rgb(colors::SELECTION_COLOR));
        const char* banner = swap_pending ? "swap" : "merge";
        XDrawString(win_.dpy(), win_.buf(), win_.gc(), vw + 6, 14,
                    banner, static_cast<int>(strlen(banner)));
    } else if (show_frag_list) {
        auto names = list_fragments(resolve_data_dir("data/fragments"));
        int fsz = std::clamp(sw / 18, 10, 18);
        int flh = fsz + 4;
        int max_rows = std::max((fh - 12) / flh, 1);
        int ncols = std::max((static_cast<int>(names.size()) + max_rows - 1) / max_rows, 1);
        int col_w = (sw - 16) / ncols;
        win_.set_font(fsz, false);
        XSetForeground(win_.dpy(), win_.gc(), win_.rgb(colors::TEXT_DIM));
        for (int i = 0; i < static_cast<int>(names.size()); ++i) {
            int col = i / max_rows, row = i % max_rows;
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
}

void X11App::draw_help_panel(int vw, int sw, int fh, int vh) {
    int H = vh;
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

    const auto& sections = help_model();
    for (size_t s = 0; s < sections.size(); ++s) {
        if (s > 0) hy += 3;
        if (hy + L.head_line_h + L.line_h > help_max_y) next_col();
        if (hy + L.head_line_h > help_max_y) continue;

        win_.set_font(L.head_sz, true);
        XSetForeground(win_.dpy(), win_.gc(), head_col);
        XDrawString(win_.dpy(), win_.buf(), win_.gc(), hx, hy,
                    sections[s].heading.c_str(), static_cast<int>(sections[s].heading.size()));
        hy += L.head_line_h;

        win_.set_font(L.body_sz, false);
        XSetForeground(win_.dpy(), win_.gc(), body_col);
        for (const auto& line : sections[s].lines) {
            if (hy + L.line_h > help_max_y) next_col();
            if (hy + L.line_h > help_max_y) break;
            XDrawString(win_.dpy(), win_.buf(), win_.gc(), hx + 4, hy,
                        line.c_str(), static_cast<int>(line.size()));
            hy += L.line_h;
        }
    }
}

void X11App::draw_command_bar() {
    int W = win_.width(), H = win_.height();
    std::string left;
    if (cmd_active_) {
        left = ":" + cmd_buf_;
        left.insert(cmd_cursor_ + 1, "|");
    } else {
        left = status_text_;
    }
    draw_cmdbar(win_, {0, H - CMDBAR_H, W, CMDBAR_H}, colors::BG_CMDBAR,
                left, info_text_, is_warning_ && !cmd_active_);
}



void X11App::update_title() {
    XStoreName(win_.dpy(), win_.win(), title_text().c_str());
}

void X11App::on_play_changed() {
    play_next_ = std::chrono::steady_clock::now() +
                 std::chrono::milliseconds(static_cast<int>(1000.0 / play_fps));
}

void X11App::reset_view() {
    selection_.clear();
    int vw = win_.width() - sidebar_w();
    int vh = win_.height() - CMDBAR_H;
    view_.reset(mol, vw, vh);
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
                                 const std::string& opt_level, int threads) {
    handle_opt_tick();

    if (!edits_allowed()) return;
    if (mol.empty()) { set_warning("No molecule loaded"); return; }

    OptimizeOptions opts;
    opts.method = method;
    opts.opt_level = opt_level;
    opts.threads = threads;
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
    int vw = win_.width() - sidebar_w();
    double vcx = vw / 2.0 + view_.pan_x;
    double vcy = (win_.height() - CMDBAR_H) / 2.0 + view_.pan_y;
    return view_.pick_atom(mol, vcx, vcy, mx, my);
}

std::vector<int> X11App::pick_atoms_in_rect(int x0, int y0, int x1, int y1) const {
    if (mol.empty()) return {};
    const int vw = win_.width() - sidebar_w();
    const int vh = win_.height() - CMDBAR_H;
    return pick_atoms_in_screen_rect(mol, view_.rotation, view_.zoom,
                                     view_.center_x, view_.center_y, view_.center_z,
                                     vw / 2.0 + view_.pan_x, vh / 2.0 + view_.pan_y,
                                     x0, y0, x1, y1);
}

// ---- Key handling ----

void X11App::handle_key(XKeyEvent& ev) {
    char text[32];
    KeySym ks;
    int len = XLookupString(&ev, text, sizeof(text), &ks, nullptr);
    bool ctrl = (ev.state & ControlMask) != 0;

    // A bare modifier press changes nothing — without this, every Shift (e.g. the
    // one before ':') repainted the whole scene.
    if (IsModifierKey(ks)) return;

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
                draw();  // a command can change anything — full repaint
                return;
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
        redraw_cmdbar();  // editing keystrokes touch nothing outside the bar
        return;
    }

    // Normal mode
    if (ks == XK_Escape) {
        if (!handle_shared_escape()) {  // opt cancel / playback pause first
            selection_.clear();
            merge_pending = false;
            swap_pending = false;
            swap_element = 0;
            update_selection_info();
        }
    } else if (len == 1 && text[0] == ':') {
        cmd_active_ = true;
        cmd_cursor_ = 0;
        hist_pos_ = -1;
        redraw_cmdbar();  // opening the bar only changes the bar
        return;
    } else {
        // Shared view/interaction keys via the keymap (same binding table as FLTK).
        KeyEvent kev = x11_key_event(ks, text, len, ctrl);
        if (InputAction a = map_key(kev, mode); a != InputAction::NoAction) {
            dispatch_action(a);
        } else if (!ctrl && len == 1 && text[0] == 'h') {
            set_status(key_hint());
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
    int vw = W - sidebar_w();  // full width while hidden, so nothing lands here
    int fh = static_cast<int>((H - CMDBAR_H) * FRAG_HEIGHT_RATIO);
    return mx >= vw && my < fh;
}

void X11App::handle_button(XButtonEvent& ev) {
    bool in_frag = in_frag_region(ev.x, ev.y);
    if (ev.button == Button4) {
        if (in_frag) frag_view_.zoom *= constants::kScrollZoomIn;
        else view_.zoom *= constants::kScrollZoomIn;
        view_.zoom = std::clamp(view_.zoom, constants::kZoomMin, constants::kZoomMax);
        frag_view_.zoom = std::clamp(frag_view_.zoom, constants::kZoomMin, constants::kZoomMax);
        draw(); return;
    }
    if (ev.button == Button5) {
        if (in_frag) frag_view_.zoom *= constants::kScrollZoomOut;
        else view_.zoom *= constants::kScrollZoomOut;
        view_.zoom = std::clamp(view_.zoom, constants::kZoomMin, constants::kZoomMax);
        frag_view_.zoom = std::clamp(frag_view_.zoom, constants::kZoomMin, constants::kZoomMax);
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
    if (fragment.empty() || !sidebar_visible) return -1;
    int W = win_.width();
    int vw = W - sidebar_w();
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
    double az = (max_ext > 0.1) ? std::min(sw, fh) * constants::kFragAutoZoomMargin / max_ext : constants::kDefaultZoom;
    double efz = frag_view_.zoom * az / constants::kDefaultZoom;
    double vcx = vw + sw / 2.0, vcy = fh / 2.0;

    int best = -1;
    double best_z = -1e30;
    for (int i = 0; i < fragment.size(); ++i) {
        auto& a = fragment.atoms[i];
        Vec3 p{a.x-fcx, a.y-fcy, a.z-fcz};
        Vec3 rp = frag_view_.rotation * p;
        double sx = vcx + rp.x * efz, sy = vcy - rp.y * efz;
        double scale = (a.Z == 1) ? constants::kAtomScaleH : constants::kAtomScaleHeavy;
        double radius = vdw_radius(a.Z) * efz * scale;
        if (radius < constants::kMinPickRadius) radius = constants::kMinPickRadius;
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
            if (expendable_h)
                snprintf(buf, sizeof(buf), "Hot:%s%d -H%d click target to merge",
                         fragment.atoms[*hot_atom].symbol.c_str(), *hot_atom, *expendable_h);
            else
                snprintf(buf, sizeof(buf), "Hot:%s%d click target to merge",
                         fragment.atoms[*hot_atom].symbol.c_str(), *hot_atom);
            set_status(buf);
        }
        draw();
        return;
    }

    int picked = pick_atom(ev.x, ev.y);

    auto result = handle_atom_click(picked);
    switch (result.action) {
        case ClickAction::PLACED:
        case ClickAction::MERGED:
            set_status(result.message);
            draw();
            return;
        case ClickAction::NONE:
        case ClickAction::SELECTION_CHANGED:
            break;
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
        redraw_viewport();
        return;
    }

    Mat3 rx = Mat3::rotation_x(dy * constants::kMouseRotateScale);
    Mat3 ry = Mat3::rotation_y(dx * constants::kMouseRotateScale);
    if (in_frag_region(drag_x_, drag_y_)) {
        frag_view_.rotation = rx * ry * frag_view_.rotation;
        drag_x_ = ev.x;
        drag_y_ = ev.y;
        draw();  // fragment lives in the sidebar
        return;
    }
    view_.rotation = rx * ry * view_.rotation;
    drag_x_ = ev.x;
    drag_y_ = ev.y;
    redraw_viewport();
}

// AppHost virtual overrides

void X11App::set_status(const std::string& s) { status_text_ = s; is_warning_ = false; }
void X11App::set_warning(const std::string& s) { status_text_ = s; is_warning_ = true; }
ViewState& X11App::get_view() { return view_; }
void X11App::do_redraw() {}  // no-op: X11 draws at end of event loop
void X11App::set_selection(const std::vector<int>& sel) { selection_ = sel; }
std::vector<int> X11App::get_selection() { return selection_; }
void X11App::clear_selection() { selection_.clear(); }
void X11App::quit() { running_ = false; }
void X11App::on_frame_changed() {
    reset_view();             // new file: reset camera + selection
    update_selection_info();  // drop the stale info_text_ readout with it
}

}  // namespace xyzedit
