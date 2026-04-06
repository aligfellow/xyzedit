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
            filepath_ = argv[i];
            break;
        }
        // skip known flags
    }
}

X11App::~X11App() {
    if (opt_thread_.joinable()) opt_thread_.join();
}

int X11App::run() {
    if (!win_.open(900, 700, "xyzedit")) {
        std::cerr << "Cannot open X11 display\n";
        return 1;
    }

    if (!filepath_.empty()) open_file(filepath_);
    else set_status("xyzedit - :e file to open, :help for commands");

    redraw();

    XEvent ev;
    while (running_) {
        bool handled_event = false;
        while (XPending(win_.dpy()) > 0) {
            XNextEvent(win_.dpy(), &ev);
            handled_event = true;
            switch (ev.type) {
                case Expose:
                    if (ev.xexpose.count == 0) redraw();
                    break;
                case ConfigureNotify:
                    win_.resize(ev.xconfigure.width, ev.xconfigure.height);
                    redraw();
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
        if (tick_optimization()) redraw();
        if (!handled_event) usleep(12000);
    }

    win_.close();
    return 0;
}

void X11App::redraw() {
    int W = win_.width(), H = win_.height();
    int sw = static_cast<int>(W * SIDEBAR_RATIO);
    int vw = W - sw;
    int vh = H - CMDBAR_H;
    int fh = static_cast<int>(vh * FRAG_HEIGHT_RATIO);

    // Main viewport
    auto main_scene = build_scene(mol_, rotation_, zoom_, pan_x_, pan_y_,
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
    if (!fragment_.empty()) {
        double fcx, fcy, fcz;
        fragment_.centroid(fcx, fcy, fcz);
        double max_ext = 0;
        for (auto& a : fragment_.atoms) {
            double dx = a.x - fcx, dy = a.y - fcy, dz = a.z - fcz;
            double ext = std::sqrt(dx*dx + dy*dy + dz*dz);
            if (ext > max_ext) max_ext = ext;
        }
        double auto_zoom = (max_ext > 0.1) ? std::min(sw, fh) * 0.35 / max_ext : 40.0;
        double effective_frag_zoom = frag_zoom_ * auto_zoom / 40.0;

        std::vector<int> fsel;
        if (hot_atom_ >= 0) fsel.push_back(hot_atom_);
        if (expendable_h_ >= 0) fsel.push_back(expendable_h_);
        auto frag_scene = build_scene(fragment_, frag_rotation_, effective_frag_zoom,
                                       0, 0, fcx, fcy, fcz,
                                       vw + sw / 2.0, fh / 2.0,
                                       fsel, true,
                                       true, true, false,
                                       font_scale_, colors::BG_VIEWPORT);
        draw_scene(win_, frag_scene, {vw, 0, sw, fh}, colors::BG_VIEWPORT);
    } else if (show_frag_list_) {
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
    // Help text - flows into a second column if needed
    int head_sz = std::clamp(sw / 16, 12, 20);
    int body_sz = std::clamp(sw / 18, 10, 18);
    int line_h = head_sz + 6;
    int help_top = fh + head_sz + 4;
    int help_max_y = H - CMDBAR_H - 4;
    int base_hx = vw + 8;
    int col_w = (sw - 12) / 2;
    int hx = base_hx;
    int hy = help_top;
    int col = 0;

    double bg_lum = 0.299 * ((colors::BG_PANEL >> 16) & 0xFF) +
                    0.587 * ((colors::BG_PANEL >> 8) & 0xFF) +
                    0.114 * (colors::BG_PANEL & 0xFF);
    unsigned long head_col = (bg_lum > 140) ? win_.rgb(0x30, 0x30, 0x30)
                                             : win_.rgb(0xC8, 0xC8, 0xC8);
    unsigned long body_col = (bg_lum > 140) ? win_.rgb(0x55, 0x55, 0x55)
                                             : win_.rgb(0x90, 0x90, 0x90);

    auto next_col = [&]() {
        if (col == 0) { col = 1; hx = base_hx + col_w; hy = help_top; }
    };

    auto heading = [&](const char* s) {
        if (hy + line_h + (line_h - 4) > help_max_y) next_col();
        if (hy + line_h > help_max_y) return;
        win_.set_font(head_sz, true);
        XSetForeground(win_.dpy(), win_.gc(), head_col);
        XDrawString(win_.dpy(), win_.buf(), win_.gc(), hx, hy,
                    s, static_cast<int>(strlen(s)));
        hy += line_h;
    };
    auto line = [&](const char* s) {
        if (hy + (line_h - 4) > help_max_y) next_col();
        if (hy + (line_h - 4) > help_max_y) return;
        win_.set_font(body_sz, false);
        XSetForeground(win_.dpy(), win_.gc(), body_col);
        XDrawString(win_.dpy(), win_.buf(), win_.gc(), hx + 4, hy,
                    s, static_cast<int>(strlen(s)));
        hy += line_h - 4;
    };
    auto gap = [&]() { hy += 4; };

    heading("Geometry");
    line(":d i j [v]  distance");
    line(":a i j k [v]  angle");
    line(":t i j k l [v]  torsion");
    line("+/- nudge selected");
    gap();
    heading("Edit");
    line(":b i j  bond toggle");
    line(":c sym  change element");
    line(":ah :dh  add/remove H");
    line(":del  :inv  delete/invert");
    gap();
    heading("Fragment");
    line(":f name  load (Tab)");
    line(":smi CCO  or  :add C");
    line(":h cycle hot  :m [i] merge");
    gap();
    heading("File");
    line(":w :e :q :wq");
    line(":n :p next/prev frame");
    line(":o [all] [gfn2] [c= m= l=]");
    line(":err print full error");
    gap();
    heading("Keys");
    line("R-drag/Shift+L box-select");
    line("L/M-drag or arrows rotate");
    line("g/G grow/shrink selection");
    line("n b l z  toggles/print");
    line("/ \\ zoom  [ ] font size");
    line("Ctrl+Z/Y undo/redo");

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

void X11App::open_file(const std::string& path) {
    try {
        total_frames_ = count_xyz_frames(path);
        if (total_frames_ > 1) {
            frames_ = read_xyz_trajectory(path);
            frame_idx_ = 0;
            mol_ = frames_[0];
        } else {
            mol_ = read_xyz(path);
            frames_.clear();
            frame_idx_ = -1;
            total_frames_ = 1;
        }
        filepath_ = path;
        history_.clear();
        last_merge_start_ = -1;
        last_merge_end_ = -1;
        reset_view();
        char buf[128];
        if (total_frames_ > 1)
            snprintf(buf, sizeof(buf), "%d atoms, frame 1/%d", mol_.size(), total_frames_);
        else
            snprintf(buf, sizeof(buf), "%d atoms, %s", mol_.size(), path.c_str());
        set_status(buf);
    } catch (const std::exception& e) {
        set_warning(e.what());
    }
}

void X11App::save_file(const std::string& path) {
    if (total_frames_ > 1 && path == filepath_) {
        set_warning("Multi-frame file! Use :w <newfile> to save single frame");
        return;
    }
    try {
        write_xyz(mol_, path);
        filepath_ = path;
        mol_.modified = false;
        update_title();
        set_status("Written: " + path);
    } catch (const std::exception& e) {
        set_warning(e.what());
    }
}

void X11App::update_title() {
    std::string t = "xyzedit";
    if (!filepath_.empty()) {
        t += " - " + filepath_;
        if (mol_.modified) t += " [modified]";
    }
    XStoreName(win_.dpy(), win_.win(), t.c_str());
}

void X11App::reset_view() {
    rotation_ = Mat3::identity();
    zoom_ = 40.0;
    pan_x_ = pan_y_ = 0;
    selection_.clear();
    if (!mol_.empty()) {
        mol_.centroid(center_x_, center_y_, center_z_);
        double max_ext = 0;
        for (auto& a : mol_.atoms) {
            double dx = a.x - center_x_, dy = a.y - center_y_, dz = a.z - center_z_;
            double ext = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (ext > max_ext) max_ext = ext;
        }
        int vw = win_.width() - static_cast<int>(win_.width() * SIDEBAR_RATIO);
        int vh = win_.height() - CMDBAR_H;
        if (max_ext > 0.1) zoom_ = std::min(vw, vh) * 0.4 / max_ext;
    }
}

void X11App::set_status(const std::string& s) {
    status_text_ = s;
    is_warning_ = false;
}

void X11App::set_warning(const std::string& s) {
    status_text_ = s;
    is_warning_ = true;
}

void X11App::update_selection_info() {
    nudge_active_ = false;
    if (selection_.empty()) {
        info_text_.clear();
        return;
    }
    info_text_ = format_selection_compact(mol_, selection_);

    char buf[128];
    if (selection_.size() == 1) {
        auto& a = mol_.atoms[selection_[0]];
        snprintf(buf, sizeof(buf), "%s%d (%.3f,%.3f,%.3f)",
                 a.symbol.c_str(), selection_[0], a.x, a.y, a.z);
    } else if (selection_.size() == 2) {
        snprintf(buf, sizeof(buf), "dist(%s%d-%s%d) = %.4f A",
                 mol_.atoms[selection_[0]].symbol.c_str(), selection_[0],
                 mol_.atoms[selection_[1]].symbol.c_str(), selection_[1],
                 mol_.distance(selection_[0], selection_[1]));
    } else if (selection_.size() == 3) {
        snprintf(buf, sizeof(buf), "angle(%s%d-%s%d-%s%d) = %.2f deg",
                 mol_.atoms[selection_[0]].symbol.c_str(), selection_[0],
                 mol_.atoms[selection_[1]].symbol.c_str(), selection_[1],
                 mol_.atoms[selection_[2]].symbol.c_str(), selection_[2],
                 mol_.angle(selection_[0], selection_[1], selection_[2]));
    } else if (selection_.size() == 4) {
        snprintf(buf, sizeof(buf), "torsion(%s%d-%s%d-%s%d-%s%d) = %.2f deg",
                 mol_.atoms[selection_[0]].symbol.c_str(), selection_[0],
                 mol_.atoms[selection_[1]].symbol.c_str(), selection_[1],
                 mol_.atoms[selection_[2]].symbol.c_str(), selection_[2],
                 mol_.atoms[selection_[3]].symbol.c_str(), selection_[3],
                 mol_.torsion(selection_[0], selection_[1], selection_[2], selection_[3]));
    } else {
        snprintf(buf, sizeof(buf), "%zu atoms selected", selection_.size());
    }
    set_status(buf);
}

void X11App::push_undo() { history_.push(mol_); }

void X11App::do_undo() {
    if (history_.undo(mol_)) {
        last_merge_start_ = -1;
        last_merge_end_ = -1;
        selection_.clear();
        set_status("Undo");
    } else {
        set_warning("Nothing to undo");
    }
}

void X11App::do_redo() {
    if (history_.redo(mol_)) {
        last_merge_start_ = -1;
        last_merge_end_ = -1;
        selection_.clear();
        set_status("Redo");
    } else {
        set_warning("Nothing to redo");
    }
}

bool X11App::edits_allowed() {
    if (!opt_running_) return true;
    set_warning("Optimization running - please wait");
    return false;
}

std::vector<int> X11App::current_partial_scope() const {
    return selection_;
}

void X11App::start_optimization(bool optimize_all, XtbMethod method, int charge, int mult,
                                 const std::string& opt_level) {
    finish_optimization_if_ready();

    if (!edits_allowed()) return;
    if (mol_.empty()) {
        set_warning("No molecule loaded");
        return;
    }

    OptimizeOptions opts;
    opts.method = method;
    opts.opt_level = opt_level;
    opts.charge = charge;
    opts.multiplicity = mult;
    opts.optimize_all = optimize_all;
    bool fallback_full = false;
    if (!optimize_all) {
        opts.active_atoms = current_partial_scope();
        if (opts.active_atoms.empty()) {
            opts.optimize_all = true;
            fallback_full = true;
        }
    }

    if (opt_thread_.joinable()) opt_thread_.join();

    Molecule snapshot = mol_;
    opt_cancel_.store(false, std::memory_order_release);
    opt_base_mol_ = snapshot;
    opt_live_applied_ = false;
    opt_last_preview_iter_ = -1;
    opt_anim_frame_ = 0;
    opt_anim_next_ = std::chrono::steady_clock::now();
    opt_running_ = true;
    {
        std::lock_guard<std::mutex> lock(opt_mutex_);
        opt_result_ready_ = false;
    }
    {
        std::lock_guard<std::mutex> lock(opt_preview_mutex_);
        opt_preview_ready_ = false;
        opt_preview_iter_ = -1;
    }

    opts.live_preview = true;
    opts.preview_interval_ms = 180;
    opts.cancel = &opt_cancel_;
    opts.on_preview = [this](const Molecule& preview, int iter) {
        std::lock_guard<std::mutex> lock(opt_preview_mutex_);
        opt_preview_mol_ = preview;
        opt_preview_iter_ = iter;
        opt_preview_ready_ = true;
    };

    const char* method_name = xtb_method_name(method);
    int n_active = static_cast<int>(opts.active_atoms.size());
    int n_total = mol_.size();
    char buf[128];
    if (fallback_full || opts.optimize_all) {
        snprintf(buf, sizeof(buf), "%s (%d atoms)", method_name, n_total);
    } else {
        snprintf(buf, sizeof(buf), "%s (%d/%d atoms)", method_name, n_active, n_total);
    }
    opt_status_prefix_ = buf;
    set_status(opt_status_prefix_ + " starting...");

    opt_thread_ = std::thread([this, snapshot, opts]() mutable {
        auto result = optimize_geometry(snapshot, opts);
        {
            std::lock_guard<std::mutex> lock(opt_mutex_);
            opt_result_ = std::move(result);
            opt_result_ready_ = true;
            opt_running_ = false;
        }
    });
}

bool X11App::apply_optimization_preview_if_ready() {
    Molecule preview;
    int iter = -1;
    bool ready = false;
    {
        std::lock_guard<std::mutex> lock(opt_preview_mutex_);
        if (opt_preview_ready_) {
            preview = opt_preview_mol_;
            iter = opt_preview_iter_;
            opt_preview_ready_ = false;
            ready = true;
        }
    }
    if (!ready) return false;

    mol_ = std::move(preview);
    mol_.filename = filepath_;
    mol_.modified = opt_base_mol_.modified;
    opt_live_applied_ = true;
    if (iter >= 0) opt_last_preview_iter_ = iter;
    return true;
}

bool X11App::finish_optimization_if_ready() {
    OptimizeResult result;
    bool ready = false;
    {
        std::lock_guard<std::mutex> lock(opt_mutex_);
        if (opt_result_ready_) {
            result = std::move(opt_result_);
            opt_result_ready_ = false;
            ready = true;
        }
    }
    if (!ready) return false;

    if (opt_thread_.joinable()) opt_thread_.join();

    if (!result.ok) {
        if (opt_live_applied_) {
            mol_ = opt_base_mol_;
            mol_.filename = filepath_;
        }
        {
            std::lock_guard<std::mutex> lock(opt_preview_mutex_);
            opt_preview_ready_ = false;
            opt_preview_iter_ = -1;
        }
        opt_live_applied_ = false;
        opt_last_preview_iter_ = -1;

        if (result.cancelled) {
            set_status("Optimization cancelled");
        } else {
            last_error_detail_ = result.msg;
            std::string summary = result.msg;
            size_t nl = summary.find('\n');
            if (nl != std::string::npos) summary = summary.substr(0, nl);
            if (summary.size() > 110) summary = summary.substr(0, 107) + "...";
            summary += " (:err for details)";
            set_warning(summary);
        }
        return true;
    }

    last_error_detail_.clear();
    if (opt_live_applied_) history_.push(opt_base_mol_);
    else push_undo();

    mol_ = std::move(result.mol);
    mol_.filename = filepath_;
    mol_.modified = true;
    {
        std::lock_guard<std::mutex> lock(opt_preview_mutex_);
        opt_preview_ready_ = false;
        opt_preview_iter_ = -1;
    }
    opt_live_applied_ = false;
    opt_last_preview_iter_ = -1;
    update_title();
    update_selection_info();
    set_status(opt_status_prefix_ + " complete");
    return true;
}

bool X11App::tick_optimization() {
    bool changed = false;

    if (apply_optimization_preview_if_ready()) changed = true;
    if (finish_optimization_if_ready()) changed = true;

    if (opt_running_) {
        auto now = std::chrono::steady_clock::now();
        if (now < opt_anim_next_) return changed;
        opt_anim_next_ = now + std::chrono::milliseconds(180);

        static const char* spinner[] = {"|", "/", "-", "\\"};
        std::string status = opt_status_prefix_ + " running ";
        status += spinner[opt_anim_frame_ % 4];
        if (opt_last_preview_iter_ >= 0) {
            status += " step ";
            status += std::to_string(opt_last_preview_iter_);
        }
        status += "  (Esc to cancel)";
        set_status(status);
        opt_anim_frame_++;
        changed = true;
    }

    return changed;
}

int X11App::pick_atom(int mx, int my) {
    int vw = win_.width() - static_cast<int>(win_.width() * SIDEBAR_RATIO);
    double vcx = vw / 2.0 + pan_x_;
    double vcy = (win_.height() - CMDBAR_H) / 2.0 + pan_y_;

    int best = -1;
    double best_z = -1e30;
    for (int i = 0; i < mol_.size(); ++i) {
        auto& a = mol_.atoms[i];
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
    if (mol_.empty()) return {};
    const int vw = win_.width() - static_cast<int>(win_.width() * SIDEBAR_RATIO);
    const int vh = win_.height() - CMDBAR_H;
    return pick_atoms_in_screen_rect(mol_, rotation_, zoom_,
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
        redraw();
        return;
    }

    // Normal mode
    double step = 0.087;  // ~5 degrees
    double pan_step = 15.0;

    if (ks == XK_Escape) {
        if (opt_running_) {
            opt_cancel_.store(true, std::memory_order_release);
            set_status("Cancelling optimization...");
        } else {
            selection_.clear();
            merge_pending_ = false;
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
            std::cout << mol_.size() << "\n" << filepath_ << "\n";
            for (auto& a : mol_.atoms)
                std::cout << a.symbol << "    " << a.x << "    " << a.y << "    " << a.z << "\n";
            std::cout << std::flush;
            set_status("XYZ printed to stdout");
        }
        else if (c == 'g') {
            selection_ = grow_selection(mol_, selection_, 1);
            update_selection_info();
        }
        else if (c == 'G') {
            selection_ = grow_selection(mol_, selection_, -1);
            update_selection_info();
        }
        else if (c == 'h') { set_status(": cmd | R/Shift+L box | L/M rotate | g/G grow/shrink | /\\ zoom | wasd pan | n b l z"); }
        else if (c == '+' || c == '-') {
            if (!edits_allowed()) { redraw(); return; }
            double sign = (c == '+') ? 1.0 : -1.0;
            if (!nudge_active_) { push_undo(); nudge_active_ = true; }
            if (selection_.size() == 2) {
                double v = mol_.distance(selection_[0], selection_[1]) + sign * 0.05;
                if (v > 0.3) mol_.set_distance(selection_[0], selection_[1], v);
                char buf[64];
                snprintf(buf, sizeof(buf), "dist = %.3f A", mol_.distance(selection_[0], selection_[1]));
                set_status(buf);
            } else if (selection_.size() == 3) {
                double v = mol_.angle(selection_[0], selection_[1], selection_[2]) + sign * 5.0;
                v = std::clamp(v, 0.5, 179.5);
                mol_.set_angle(selection_[0], selection_[1], selection_[2], v);
                char buf[64];
                snprintf(buf, sizeof(buf), "angle = %.1f deg", mol_.angle(selection_[0], selection_[1], selection_[2]));
                set_status(buf);
            } else if (selection_.size() == 4) {
                double v = mol_.torsion(selection_[0], selection_[1], selection_[2], selection_[3]) + sign * 5.0;
                mol_.set_torsion(selection_[0], selection_[1], selection_[2], selection_[3], v);
                char buf[64];
                snprintf(buf, sizeof(buf), "torsion = %.1f deg",
                         mol_.torsion(selection_[0], selection_[1], selection_[2], selection_[3]));
                set_status(buf);
            }
        }
    }
    if (ctrl) {
        if (ks == XK_z || ks == XK_Z) do_undo();
        else if (ks == XK_y || ks == XK_Y) do_redo();
        // No Ctrl+S -vim-style :w only
    }
    redraw();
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
        redraw(); return;
    }
    if (ev.button == Button5) {
        if (in_frag) frag_zoom_ *= 0.9;
        else zoom_ *= 0.95;
        zoom_ = std::clamp(zoom_, 10.0, 300.0);
        frag_zoom_ = std::clamp(frag_zoom_, 10.0, 300.0);
        redraw(); return;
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
    if (fragment_.empty()) return -1;
    int W = win_.width();
    int vw = W - static_cast<int>(W * SIDEBAR_RATIO);
    int sw = W - vw;
    int fh = static_cast<int>((win_.height() - CMDBAR_H) * FRAG_HEIGHT_RATIO);

    double fcx, fcy, fcz;
    fragment_.centroid(fcx, fcy, fcz);
    double max_ext = 0;
    for (auto& a : fragment_.atoms) {
        double dx = a.x-fcx, dy = a.y-fcy, dz = a.z-fcz;
        double ext = std::sqrt(dx*dx+dy*dy+dz*dz);
        if (ext > max_ext) max_ext = ext;
    }
    double az = (max_ext > 0.1) ? std::min(sw, fh) * 0.35 / max_ext : 40.0;
    double efz = frag_zoom_ * az / 40.0;
    double vcx = vw + sw / 2.0, vcy = fh / 2.0;

    int best = -1;
    double best_z = -1e30;
    for (int i = 0; i < fragment_.size(); ++i) {
        auto& a = fragment_.atoms[i];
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
        redraw();
        return;
    }

    box_selecting_ = false;
    dragging_ = false;
    drag_button_ = 0;

    // Only left-click (without shift) toggles atoms; ignore right-click and drags
    if (!is_left || shift_drag_ || was_dragging) return;

    // Click in fragment region -select hot atom / cycle H
    if (in_frag_region(ev.x, ev.y) && !fragment_.empty()) {
        int fpicked = pick_frag_atom(ev.x, ev.y);
        if (fpicked >= 0) {
            if (fragment_.atoms[fpicked].Z == 1 && fragment_.adj[fpicked].size() == 1) {
                // Clicked terminal H -set parent as hot, this H as expendable
                hot_atom_ = fragment_.adj[fpicked][0];
                expendable_h_ = fpicked;
            } else if (fpicked == hot_atom_) {
                // Cycle expendable H
                std::vector<int> th;
                for (int nb : fragment_.adj[hot_atom_])
                    if (fragment_.atoms[nb].Z == 1 && fragment_.adj[nb].size() == 1)
                        th.push_back(nb);
                if (!th.empty()) {
                    int cur = -1;
                    for (int i = 0; i < (int)th.size(); ++i)
                        if (th[i] == expendable_h_) { cur = i; break; }
                    expendable_h_ = th[(cur + 1) % th.size()];
                }
            } else {
                // New hot atom
                hot_atom_ = fpicked;
                expendable_h_ = -1;
                for (int nb : fragment_.adj[hot_atom_])
                    if (fragment_.atoms[nb].Z == 1 && fragment_.adj[nb].size() == 1)
                        { expendable_h_ = nb; break; }
            }
            merge_pending_ = true;
            selection_.clear();
            char buf[64];
            if (expendable_h_ >= 0)
                snprintf(buf, sizeof(buf), "Hot:%s%d -H%d click target to merge",
                         fragment_.atoms[hot_atom_].symbol.c_str(), hot_atom_, expendable_h_);
            else
                snprintf(buf, sizeof(buf), "Hot:%s%d click target to merge",
                         fragment_.atoms[hot_atom_].symbol.c_str(), hot_atom_);
            set_status(buf);
        }
        redraw();
        return;
    }

    int picked = pick_atom(ev.x, ev.y);

    // Empty canvas + fragment loaded: click anywhere to place
    if (mol_.empty() && !fragment_.empty()) {
        if (!edits_allowed()) { redraw(); return; }
        push_undo();
        mol_ = fragment_;
        fragment_ = Molecule{};
        merge_pending_ = false;
        set_status("Placed fragment");
        return;
    }

    // Auto-merge: click atom to merge
    if (merge_pending_ && picked >= 0) {
        if (!edits_allowed()) { redraw(); return; }
        merge_pending_ = false;
        if (!fragment_.empty()) {
            push_undo();
            auto result = merge_fragment(mol_, fragment_, picked, hot_atom_, expendable_h_);
            if (result.ok) {
                last_merge_start_ = result.new_bond_start;
                last_merge_end_ = result.new_bond_end;
                selection_.clear();
                set_status("Merged");
            } else {
                set_warning(result.msg);
            }
        }
        redraw();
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
    redraw();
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
        redraw();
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
    redraw();
}

// ---- Command execution (ported from app.cpp) ----

static bool is_int(const std::string& s) {
    try { std::stoi(s); return true; } catch (...) { return false; }
}

void X11App::execute_command(const std::string& cmd_str) {
    try {
    // Local helper: print last full error details.
    std::string local = cmd_str;
    local.erase(0, local.find_first_not_of(" \t"));
    while (!local.empty() && (local.back() == ' ' || local.back() == '\t')) local.pop_back();
    if (local == "err" || local == "error") {
        if (last_error_detail_.empty()) {
            set_warning("No detailed error available");
        } else {
            std::cerr << "==== xyzedit last error ====\n"
                      << last_error_detail_ << "\n"
                      << "==== end ====\n";
            set_status("Last error printed to stderr");
        }
        redraw();
        return;
    }

    auto cmd = parse_command(cmd_str);
    if (!cmd.error.empty()) { set_warning(cmd.error); return; }

    if (opt_running_ && cmd.type != CmdType::HELP && cmd.type != CmdType::QUIT) {
        set_warning("Optimization running - please wait");
        redraw();
        return;
    }

    bool is_edit = (cmd.type == CmdType::DIST && cmd.args.size() >= 3) ||
                   (cmd.type == CmdType::ANGLE && cmd.args.size() >= 4) ||
                   (cmd.type == CmdType::TORSION && cmd.args.size() >= 5) ||
                   cmd.type == CmdType::DELETE || cmd.type == CmdType::BOND ||
                   cmd.type == CmdType::ADD_ATOM || cmd.type == CmdType::ADD_H ||
                   cmd.type == CmdType::DEL_H || cmd.type == CmdType::CHANGE ||
                   cmd.type == CmdType::INVERT;
    if (is_edit) push_undo();

    switch (cmd.type) {
        case CmdType::QUIT: {
            bool force = (!cmd.args.empty() && cmd.args[0] == "!");
            bool save_quit = (!cmd.args.empty() && cmd.args[0] == "wq");
            if (save_quit && !filepath_.empty()) save_file(filepath_);
            if (!force && !save_quit && mol_.modified) {
                set_warning("Unsaved changes. Use :q! or :wq");
                break;
            }
            running_ = false;
            break;
        }

        case CmdType::WRITE:
            if (!cmd.args.empty()) save_file(cmd.args[0]);
            else if (!filepath_.empty()) save_file(filepath_);
            else set_warning("No filename. :w <file>");
            break;

        case CmdType::EDIT:
            open_file(cmd.args[0]);
            break;

        case CmdType::DIST: {
            int i = std::stoi(cmd.args[0]), j = std::stoi(cmd.args[1]);
            if (cmd.args.size() == 3) {
                auto r = mol_.set_distance(i, j, std::stod(cmd.args[2]));
                if (!r.ok) set_warning(r.msg);
                else { char b[64]; snprintf(b,64,"dist(%d-%d) = %.4f A",i,j,mol_.distance(i,j)); set_status(b); }
            } else {
                char b[64]; snprintf(b,64,"dist(%d-%d) = %.4f A",i,j,mol_.distance(i,j)); set_status(b);
            }
            selection_ = {i, j};
            break;
        }
        case CmdType::ANGLE: {
            int i=std::stoi(cmd.args[0]),j=std::stoi(cmd.args[1]),k=std::stoi(cmd.args[2]);
            if (cmd.args.size()==4) {
                auto r=mol_.set_angle(i,j,k,std::stod(cmd.args[3]));
                if(!r.ok)set_warning(r.msg);
                else{char b[64];snprintf(b,64,"angle(%d-%d-%d) = %.2f",i,j,k,mol_.angle(i,j,k));set_status(b);}
            } else {char b[64];snprintf(b,64,"angle(%d-%d-%d) = %.2f",i,j,k,mol_.angle(i,j,k));set_status(b);}
            selection_ = {i, j, k};
            break;
        }
        case CmdType::TORSION: {
            int i=std::stoi(cmd.args[0]),j=std::stoi(cmd.args[1]),
                k=std::stoi(cmd.args[2]),l=std::stoi(cmd.args[3]);
            if (cmd.args.size()==5) {
                auto r=mol_.set_torsion(i,j,k,l,std::stod(cmd.args[4]));
                if(!r.ok)set_warning(r.msg);
            } else {char b[64];snprintf(b,64,"tor(%d-%d-%d-%d)=%.2f",i,j,k,l,mol_.torsion(i,j,k,l));set_status(b);}
            selection_ = {i, j, k, l};
            break;
        }
        case CmdType::BOND: {
            int i=std::stoi(cmd.args[0]),j=std::stoi(cmd.args[1]);
            if(mol_.has_bond(i,j)){mol_.remove_bond(i,j);set_status("Bond removed");}
            else{mol_.add_bond(i,j);set_status("Bond added");}
            break;
        }
        case CmdType::DELETE: {
            std::vector<int> del;
            if(!cmd.args.empty()) for(auto&a:cmd.args)del.push_back(std::stoi(a));
            else del=selection_;
            if(del.empty()){set_warning("No atoms");break;}
            std::sort(del.rbegin(),del.rend());
            for(int idx:del)mol_.remove_atom(idx);
            selection_.clear();
            set_status("Deleted");
            break;
        }
        case CmdType::CHANGE: {
            std::string sym=cmd.args[0]; int Z=element_number(sym);
            if(Z==0){set_warning("Unknown: "+sym);break;}
            std::vector<int> targets;
            if(cmd.args.size()>=2) targets.push_back(std::stoi(cmd.args[1]));
            else targets=selection_;
            if(targets.empty()){set_warning("Select atom(s)");break;}
            for(int idx:targets){
                if(idx>=0&&idx<mol_.size()){mol_.atoms[idx].Z=Z;mol_.atoms[idx].symbol=element_symbol(Z);}
            }
            mol_.modified=true; set_status(":c "+sym);
            break;
        }
        case CmdType::ADD_H: {
            std::vector<int> targets;
            for(auto&x:cmd.args)if(is_int(x))targets.push_back(std::stoi(x));
            if(targets.empty())targets=selection_;
            if(targets.empty()){set_warning("Select atom(s)");break;}
            int added=add_hydrogens_geom(mol_,targets);
            char b[32];snprintf(b,32,":ah -added %d H",added);set_status(b);
            break;
        }
        case CmdType::DEL_H: {
            std::vector<int> targets;
            for(auto&x:cmd.args)if(is_int(x))targets.push_back(std::stoi(x));
            if(targets.empty())targets=selection_;
            if(targets.empty()){set_warning("Select atom(s)");break;}
            int rm=0; std::vector<int> parents;
            for(int idx:targets){
                int t=idx;
                if(mol_.atoms[idx].Z==1&&!mol_.adj[idx].empty())t=mol_.adj[idx][0];
                for(int nb:mol_.adj[t]){
                    if(mol_.atoms[nb].Z==1&&mol_.adj[nb].size()==1){
                        mol_.remove_atom(nb);if(t>nb)t--;parents.push_back(t);rm++;break;
                    }
                }
            }
            redistribute_hydrogens(mol_,parents);
            selection_.clear();
            char b[32];snprintf(b,32,":dh -removed %d H",rm);set_status(b);
            break;
        }
        case CmdType::ADD_ATOM: {
            std::string sym=cmd.args[0]; int Z=element_number(sym);
            if(Z==0){set_warning("Unknown: "+sym);break;}
            fragment_=Molecule{}; fragment_.add_atom(Z,0,0,0);
            auto gv=[](int z)->int{
                switch(z){case 5:return 3;case 6:return 4;case 7:return 3;
                case 8:return 2;case 9:return 1;case 14:return 4;case 15:return 3;
                case 16:return 2;case 17:return 1;default:return 0;}
            };
            for(int i=0;i<gv(Z);++i)add_hydrogens_geom(fragment_,{0});
            hot_atom_=0; expendable_h_=-1;
            for(int nb:fragment_.adj[0])
                if(fragment_.atoms[nb].Z==1&&fragment_.adj[nb].size()==1){expendable_h_=nb;break;}
            if(cmd.args.size()>=2){
                int t=std::stoi(cmd.args[1]);
                if(t>=0&&t<mol_.size()){
                    if(!edits_allowed()) break;
                    push_undo();
                    auto r=merge_fragment(mol_,fragment_,t,hot_atom_,expendable_h_);
                    if(r.ok){
                        last_merge_start_ = r.new_bond_start;
                        last_merge_end_ = r.new_bond_end;
                        set_status("Added "+sym);
                    } else set_warning(r.msg);
                }
            } else if(mol_.empty()) {
                merge_pending_=true; selection_.clear();
                set_status("Fragment loaded - :m to place");
            } else {
                merge_pending_=true; selection_.clear();
                set_status("Click atom to replace with "+sym);
            }
            break;
        }
        case CmdType::SMILES: {
#ifndef HAS_RDKIT
            set_warning("No RDKit -use element symbol or XYZ fragment");
            break;
#else
            std::string smi; for(auto&a:cmd.args)smi+=a;
            try {
                fragment_=smiles_to_mol(smi);
                hot_atom_=0; expendable_h_=-1;
                for(int i=0;i<fragment_.size();++i)
                    if(fragment_.atoms[i].Z!=1){hot_atom_=i;break;}
                for(int nb:fragment_.adj[hot_atom_])
                    if(fragment_.atoms[nb].Z==1&&fragment_.adj[nb].size()==1){expendable_h_=nb;break;}
                merge_pending_=true; selection_.clear();
                if(mol_.empty())
                    set_status("Fragment loaded - :m to place, or :h to set hot atom");
                else {
                    char b[64];snprintf(b,64,"%d atoms - click target",fragment_.size());set_status(b);
                }
            } catch(const std::exception&e){set_warning(e.what());}
            break;
#endif
        }
        case CmdType::HOT: {
            if(fragment_.empty()){set_warning("No fragment");break;}
            if(cmd.args.empty()){
                // Cycle expendable H
                std::vector<int> th;
                for(int nb:fragment_.adj[hot_atom_])
                    if(fragment_.atoms[nb].Z==1&&fragment_.adj[nb].size()==1)th.push_back(nb);
                if(!th.empty()){
                    int cur=-1;
                    for(int i=0;i<(int)th.size();++i)if(th[i]==expendable_h_){cur=i;break;}
                    expendable_h_=th[(cur+1)%th.size()];
                }
            } else {
                hot_atom_=std::stoi(cmd.args[0]);
                expendable_h_=-1;
                for(int nb:fragment_.adj[hot_atom_])
                    if(fragment_.atoms[nb].Z==1&&fragment_.adj[nb].size()==1){expendable_h_=nb;break;}
            }
            merge_pending_=true; selection_.clear();
            char b[64];
            if(expendable_h_>=0)snprintf(b,64,"Hot:%s%d -H%d :h cycle :m merge",
                fragment_.atoms[hot_atom_].symbol.c_str(),hot_atom_,expendable_h_);
            else snprintf(b,64,"Hot:%s%d :m merge",fragment_.atoms[hot_atom_].symbol.c_str(),hot_atom_);
            set_status(b);
            break;
        }
        case CmdType::MERGE: {
            if(fragment_.empty()){set_warning("No fragment");break;}
            if(cmd.args.empty() && !mol_.empty()) {
                set_warning("Usage: :m i (molecule not empty)");
                break;
            }
            if(mol_.empty()) {
                // Empty canvas - place fragment directly
                if(!edits_allowed()) break;
                push_undo();
                mol_ = fragment_;
                fragment_ = Molecule{};
                merge_pending_ = false;
                set_status("Placed fragment");
                break;
            }
            int t=std::stoi(cmd.args[0]);
            if(t<0||t>=mol_.size()){set_warning("Invalid index");break;}
            if(!edits_allowed()) break;
            push_undo();
            auto r=merge_fragment(mol_,fragment_,t,hot_atom_,expendable_h_);
            if(r.ok){
                last_merge_start_ = r.new_bond_start;
                last_merge_end_ = r.new_bond_end;
                merge_pending_ = false;
                selection_.clear();
                for (int i = r.new_bond_start; i <= r.new_bond_end; ++i)
                    selection_.push_back(i);
                update_selection_info();
                set_status("Merged (selected)");
            }
            else set_warning(r.msg);
            break;
        }
        case CmdType::FRAG: {
            if (cmd.args.empty() || cmd.args[0] == "help") {
                // List available fragments
                fragment_ = Molecule{};
                merge_pending_ = false;
                hot_atom_ = -1;
                expendable_h_ = -1;
                show_frag_list_ = true;
                set_status(":f name to load");
            } else if (cmd.args[0] == "clear") {
                fragment_ = Molecule{};
                merge_pending_ = false;
                hot_atom_ = -1;
                expendable_h_ = -1;
                show_frag_list_ = false;
                set_status("Fragment cleared");
            } else {
                std::string name = cmd.args[0];
                std::string path = resolve_data_dir("data/fragments") + "/" + name + ".xyz";
                try {
                    fragment_ = load_fragment(path);
                    hot_atom_ = 0;
                    for (int i = 0; i < fragment_.size(); ++i)
                        if (fragment_.atoms[i].Z != 1) { hot_atom_ = i; break; }
                    expendable_h_ = -1;
                    for (int nb : fragment_.adj[hot_atom_])
                        if (fragment_.atoms[nb].Z == 1 && fragment_.adj[nb].size() == 1)
                            { expendable_h_ = nb; break; }
                    merge_pending_ = true;
                    show_frag_list_ = false;
                    selection_.clear();
                    char b[64];
                    snprintf(b, 64, "%s - click target to merge", name.c_str());
                    set_status(b);
                } catch (const std::exception& e) {
                    set_warning(std::string("Fragment not found: ") + name);
                }
            }
            break;
        }
        case CmdType::INVERT: {
            int center=-1;
            if(!cmd.args.empty())center=std::stoi(cmd.args[0]);
            else if(!selection_.empty())center=selection_[0];
            if(center<0||center>=mol_.size()){set_warning("Select stereocenter");break;}
            auto& nbrs=mol_.adj[center];
            if(nbrs.size()<3){set_warning("Not a stereocenter");break;}
            struct Sub{int idx;int sz;};
            std::vector<Sub> cands;
            for(int n:nbrs)if(!mol_.in_same_ring(center,n))
                cands.push_back({n,(int)mol_.downstream(center,n).size()});
            std::sort(cands.begin(),cands.end(),[](const Sub&a,const Sub&b){return a.sz<b.sz;});
            if(cands.size()<2){set_warning("Cannot invert");break;}
            int na=cands[0].idx,nb=cands[1].idx;
            auto ta=mol_.downstream(center,na),tb=mol_.downstream(center,nb);
            Vec3 pc{mol_.atoms[center].x,mol_.atoms[center].y,mol_.atoms[center].z};
            Vec3 pa{mol_.atoms[na].x,mol_.atoms[na].y,mol_.atoms[na].z};
            Vec3 pb{mol_.atoms[nb].x,mol_.atoms[nb].y,mol_.atoms[nb].z};
            Vec3 normal=(pa-pb).normalized();
            auto refl=[&](int idx){
                Vec3 p{mol_.atoms[idx].x,mol_.atoms[idx].y,mol_.atoms[idx].z};
                double proj=(p-pc).dot(normal);
                mol_.atoms[idx].x-=2*proj*normal.x;
                mol_.atoms[idx].y-=2*proj*normal.y;
                mol_.atoms[idx].z-=2*proj*normal.z;
            };
            for(int idx:ta)refl(idx);
            for(int idx:tb)refl(idx);
            mol_.modified=true; set_status(":inv done");
            break;
        }
        case CmdType::SELECT:
            for (auto& a : cmd.args) {
                int idx = std::stoi(a);
                if (idx < 0 || idx >= mol_.size()) continue;
                auto it = std::find(selection_.begin(), selection_.end(), idx);
                if (it != selection_.end()) selection_.erase(it);
                else selection_.push_back(idx);
            }
            update_selection_info();
            break;
        case CmdType::NEXT:
            if(frame_idx_<0||frames_.empty()){set_warning("Not multi-frame");break;}
            if(frame_idx_>=(int)frames_.size()-1){set_warning("Last frame");break;}
            frame_idx_++;mol_=frames_[frame_idx_];history_.clear();
            last_merge_start_ = -1;
            last_merge_end_ = -1;
            reset_view();
            {char b[32];snprintf(b,32,"Frame %d/%d",frame_idx_+1,total_frames_);set_status(b);}
            break;
        case CmdType::PREV:
            if(frame_idx_<0||frames_.empty()){set_warning("Not multi-frame");break;}
            if(frame_idx_<=0){set_warning("First frame");break;}
            frame_idx_--;mol_=frames_[frame_idx_];history_.clear();
            last_merge_start_ = -1;
            last_merge_end_ = -1;
            reset_view();
            {char b[32];snprintf(b,32,"Frame %d/%d",frame_idx_+1,total_frames_);set_status(b);}
            break;
        case CmdType::OPT: {
            bool optimize_all = false;
            XtbMethod method = XtbMethod::GFNFF;
            int opt_charge = 0;
            int opt_mult = 1;
            std::string opt_level = "loose";
            bool bad = false;
            for (std::string tok : cmd.args) {
                std::transform(tok.begin(), tok.end(), tok.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (tok == "all") {
                    optimize_all = true;
                } else if (tok == "gfn2" || tok == "gfn2-xtb") {
                    method = XtbMethod::GFN2;
                } else if (tok == "gfnff") {
                    method = XtbMethod::GFNFF;
                } else if (tok.substr(0, 2) == "c=" || tok.substr(0, 5) == "chrg=") {
                    size_t eq = tok.find('=');
                    try { opt_charge = std::stoi(tok.substr(eq + 1)); }
                    catch (...) { bad = true; break; }
                } else if (tok.substr(0, 2) == "m=" || tok.substr(0, 5) == "mult=") {
                    size_t eq = tok.find('=');
                    try { opt_mult = std::stoi(tok.substr(eq + 1)); }
                    catch (...) { bad = true; break; }
                } else if (tok.substr(0, 2) == "l=" || tok.substr(0, 6) == "level=") {
                    size_t eq = tok.find('=');
                    std::string lv = tok.substr(eq + 1);
                    if (lv == "crude" || lv == "sloppy" || lv == "loose" || lv == "lax" ||
                        lv == "normal" || lv == "tight" || lv == "vtight" || lv == "extreme") {
                        opt_level = lv;
                    } else { bad = true; break; }
                } else {
                    bad = true;
                    break;
                }
            }
            if (bad) {
                set_warning("Usage: :o [all] [gfn2] [c=N] [m=N] [l=loose]");
                break;
            }
            start_optimization(optimize_all, method, opt_charge, opt_mult, opt_level);
            break;
        }
        case CmdType::HELP:
            set_status(":d :a :t :b :s :c :ah :dh :del :add :smi :f :h :m :inv :o :err :w :e :n :p :q");
            break;
        default:
            set_warning("Not implemented");
            break;
    }
    } catch (const std::exception& e) { set_warning(e.what()); }
    redraw();
}

}  // namespace xyzedit
