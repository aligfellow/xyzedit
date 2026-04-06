#include "gui/app.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/fl_ask.H>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <set>

#include "core/commands.h"
#include "core/elements.h"
#include "core/fragments.h"
#include "core/hydrogens.h"
#include "core/math3d.h"
#include "core/optimizer.h"
#include "core/paths.h"
#include "core/selection.h"
#ifdef HAS_RDKIT
#include "core/smiles.h"
#endif
#include "core/xyz_io.h"
#include "gui/theme.h"

namespace xyzedit {

// Button labels used to identify which was clicked
// (FLTK's user_data and callback data share the same slot,
// so we can't use user_data for button IDs)

// Custom window that calls App::relayout() on resize
class AppWindow : public Fl_Double_Window {
public:
    App* app = nullptr;
    AppWindow(int w, int h, const char* t) : Fl_Double_Window(w, h, t) {}
    void resize(int X, int Y, int W, int H) override {
        Fl_Double_Window::resize(X, Y, W, H);
        if (app) app->relayout();
    }
};


App::App(int argc, char** argv) {
    std::string theme_name = "dark";
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "-l") == 0) theme_name = "light";
        else if (std::strcmp(argv[i], "-d") == 0) theme_name = "dark";
    }
    theme::apply(theme_name);

    auto* win = new AppWindow(900, 700, "xyzedit");
    win->app = this;
    window_.reset(win);
    window_->color(theme::fl_rgb(theme::BG_PANEL));
    window_->callback(window_cb, this);

    // Viewport fills left side, command bar at bottom
    int vy = 0;
    int vh = 700 - CMDBAR_H;
    int sw = static_cast<int>(900 * SIDEBAR_RATIO);
    int vw = 900 - sw;
    viewport_ = new MolViewport(0, vy, vw, vh);
    viewport_->callback(viewport_cb, this);

    // Key handler from viewport
    viewport_->on_key = [this](int key) {
        if (opt_running_ && key != ':' && key != 'h' && key != FL_Escape) {
            cmdbar_->set_warning("Optimization running - please wait");
            return;
        }
        if (key == FL_Escape) {
            if (opt_running_) {
                opt_cancel_.store(true, std::memory_order_release);
                cmdbar_->set_status("Cancelling optimization...");
            } else {
                viewport_->clear_selection();
                update_selection_info();
                merge_pending_ = false;
                set_mode(Mode::NONE);
            }
        } else if (key == ':') {
            cmdbar_->activate_command();
        } else if (key == ('z' | 0x1000)) {
            do_undo();
        } else if (key == ('y' | 0x1000)) {
            do_redo();
        } else if (key == 'z') {
            // Print XYZ to stdout
            std::cout << mol_.size() << "\n" << filepath_ << "\n";
            for (auto& a : mol_.atoms)
                std::cout << a.symbol << "    " << a.x << "    " << a.y << "    " << a.z << "\n";
            std::cout << std::flush;
            cmdbar_->set_status("XYZ printed to stdout");
        } else if (key == 'g') {
            viewport_->selection = grow_selection(mol_, viewport_->selection, 1);
            viewport_->redraw();
            update_selection_info();
        } else if (key == 'G') {
            viewport_->selection = grow_selection(mol_, viewport_->selection, -1);
            viewport_->redraw();
            update_selection_info();
        } else if (key == 'h') {
            cmdbar_->set_status(
                ": cmd | R/Shift+L box | L/M rotate | g/G grow/shrink | /\\ zoom | wasd pan | n b l z");
        } else if (key == '+' || key == '-') {
            auto& sel = viewport_->selection;
            double sign = (key == '+') ? 1.0 : -1.0;
            // Batch undo: only push on first nudge in a chain
            if (!nudge_active_) {
                push_undo();
                nudge_active_ = true;
            }
            if (sel.size() == 2) {
                double d = mol_.distance(sel[0], sel[1]) + sign * 0.05;
                if (d > 0.3) {
                    mol_.set_distance(sel[0], sel[1], d);
                    viewport_->redraw();
                    update_title();
                    char buf[64];
                    snprintf(buf, sizeof(buf), "dist = %.3f A", mol_.distance(sel[0], sel[1]));
                    cmdbar_->set_status(buf);
                }
            } else if (sel.size() == 3) {
                double a = mol_.angle(sel[0], sel[1], sel[2]) + sign * 5.0;
                // Allow approaching but not hitting exact 0/180 (acos singularity)
                a = std::clamp(a, 0.5, 179.5);
                mol_.set_angle(sel[0], sel[1], sel[2], a);
                viewport_->redraw();
                update_title();
                char buf[64];
                snprintf(buf, sizeof(buf), "angle = %.1f deg", mol_.angle(sel[0], sel[1], sel[2]));
                cmdbar_->set_status(buf);
            } else if (sel.size() == 4) {
                double t = mol_.torsion(sel[0], sel[1], sel[2], sel[3]) + sign * 5.0;
                mol_.set_torsion(sel[0], sel[1], sel[2], sel[3], t);
                viewport_->redraw();
                update_title();
                char buf[64];
                snprintf(buf, sizeof(buf), "torsion = %.1f deg",
                         mol_.torsion(sel[0], sel[1], sel[2], sel[3]));
                cmdbar_->set_status(buf);
            }
            geom_panel_->update(mol_, sel);
        }
    };

    // Right sidebar layout
    constexpr int TOOLS_H = 28;
    constexpr int HELP_H = 90;
    constexpr int GEOM_H = 100;
    int frag_h = vh - TOOLS_H - GEOM_H - HELP_H;
    frag_panel_ = new FragPanel(vw, vy, sw, frag_h, resolve_data_dir("data/fragments"));
    frag_panel_->on_interaction = [this]() {
        set_mode(Mode::NONE);  // deselect active tool
    };
    frag_panel_->on_hot_atom_picked = [this]() {
        viewport_->clear_selection();
        merge_pending_ = true;
        cmdbar_->set_status("Click atom in main mol to replace");
    };
    frag_panel_->on_merge = [this]() {
        if (!edits_allowed()) return;
        auto& sel = viewport_->selection;
        if (sel.empty()) {
            cmdbar_->set_warning("Select target atom in main molecule");
            return;
        }
        if (frag_panel_->fragment.empty()) {
            cmdbar_->set_warning("Load a fragment first");
            return;
        }
        push_undo();
        auto result = merge_fragment(mol_, frag_panel_->fragment,
                                     sel[0], frag_panel_->hot_atom,
                                     frag_panel_->expendable_h);
        if (!result.ok) {
            cmdbar_->set_warning(result.msg);
            return;
        }
        // Fragment is rigid - preserves geometry from SMILES/XYZ.
        last_merge_start_ = result.new_bond_start;
        last_merge_end_ = result.new_bond_end;
        viewport_->clear_selection();
        viewport_->redraw();
        update_title();
        char buf[64];
        snprintf(buf, sizeof(buf), "Merged: %d new atoms",
                 result.new_bond_end - result.new_bond_start + 1);
        cmdbar_->set_status(buf);
    };

    // Tool buttons between fragment and geometry panels
    int tools_y = vy + frag_h;
    tools_ = new Fl_Group(vw, tools_y, sw, TOOLS_H);
    tools_->box(FL_FLAT_BOX);
    tools_->color(theme::fl_rgb(theme::BG_TOOLBAR));
    {
        int tx = vw + 4;
        auto mk = [&](int bw, const char* label) {
            auto* b = new Fl_Button(tx, tools_y + 3, bw, TOOLS_H - 6, label);
            b->box(FL_ROUNDED_BOX);
            b->down_box(FL_ROUNDED_BOX);
            b->color(theme::fl_rgb(theme::BG_TOOLBAR));
            b->selection_color(theme::fl_rgb(theme::SELECTION_COLOR));
            b->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
            b->labelsize(11);
            b->callback(btn_cb, this);
            tx += bw + 2;
            return b;
        };
        mk(32, "Del");
        mk(38, "Bond");
        mk(26, "+H");
        mk(26, "-H");
    }
    tools_->end();

    int geom_y = tools_y + TOOLS_H;
    geom_panel_ = new GeomPanel(vw, geom_y, sw, GEOM_H);

    // Quick reference at bottom of sidebar
    int help_y = geom_y + GEOM_H;
    help_box_ = new Fl_Box(vw, help_y, sw, HELP_H);
    help_box_->box(FL_FLAT_BOX);
    help_box_->color(theme::fl_rgb(theme::BG_STATUSBAR));
    help_box_->labelcolor(theme::fl_rgb(theme::TEXT_DIM));
    help_box_->labelfont(FL_COURIER);
    help_box_->labelsize(12);
    help_box_->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_TOP);
    help_box_->copy_label(
        " :d :a :t  geometry  +/- nudge\n"
        " :b bond   :c change :s select\n"
        " :ah :dh   :del       :add :smi\n"
        " :o [all] [gfn2] [c= m= l=] :err\n"
        " :w :e :q  :n :p      Ctrl+Z/Y\n"
        " / \\ zoom  [ ] font   h help\n"
        " R/Shift+L box  L/M rot  scroll");
    geom_panel_->on_drag_start = [this]() {
        if (!edits_allowed()) return;
        push_undo();
    };
    geom_panel_->on_distance = [this](int i, int j, double val) {
        if (!edits_allowed()) return;
        auto result = mol_.set_distance(i, j, val);
        if (result.ok) {
            viewport_->redraw();
            update_title();
        } else {
            cmdbar_->set_warning(result.msg);
        }
    };
    geom_panel_->on_angle = [this](int i, int j, int k, double val) {
        if (!edits_allowed()) return;
        auto result = mol_.set_angle(i, j, k, val);
        if (result.ok) {
            viewport_->redraw();
            update_title();
        } else {
            cmdbar_->set_warning(result.msg);
        }
    };
    geom_panel_->on_torsion = [this](int i, int j, int k, int l, double val) {
        if (!edits_allowed()) return;
        auto result = mol_.set_torsion(i, j, k, l, val);
        if (result.ok) {
            viewport_->redraw();
            update_title();
        } else {
            cmdbar_->set_warning(result.msg);
        }
    };

    // Command bar at bottom
    cmdbar_ = new CommandBar(0, 700 - CMDBAR_H, 900, CMDBAR_H);
    cmdbar_->on_command = [this](const std::string& cmd) { execute_command(cmd); };

    window_->resizable(window_.get());
    window_->size_range(600, 400);
    window_->end();

    // Load file from command line
    if (argc > 1) {
        open_file(argv[1]);
    }
}

App::~App() {
    Fl::remove_timeout(opt_anim_cb, this);
    if (opt_thread_.joinable()) opt_thread_.join();
    delete err_buffer_;
    err_buffer_ = nullptr;
}

int App::run() {
    window_->show();
    return Fl::run();
}

bool App::edits_allowed() {
    if (!opt_running_) return true;
    cmdbar_->set_warning("Optimization running - please wait");
    return false;
}

std::vector<int> App::current_partial_scope() const {
    return viewport_->selection;
}

void App::apply_optimization_preview_if_ready() {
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
    if (!ready) return;

    mol_ = std::move(preview);
    mol_.filename = filepath_;
    mol_.modified = opt_base_mol_.modified;
    opt_live_applied_ = true;
    if (iter >= 0) opt_last_preview_iter_ = iter;
    geom_panel_->update(mol_, viewport_->selection);
    viewport_->redraw();
}

void App::finish_optimization_if_ready() {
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
    if (!ready) return;

    if (opt_thread_.joinable()) opt_thread_.join();

    if (!result.ok) {
        if (opt_live_applied_) {
            mol_ = opt_base_mol_;
            mol_.filename = filepath_;
            geom_panel_->update(mol_, viewport_->selection);
        }
        {
            std::lock_guard<std::mutex> lock(opt_preview_mutex_);
            opt_preview_ready_ = false;
            opt_preview_iter_ = -1;
        }
        opt_live_applied_ = false;
        opt_last_preview_iter_ = -1;
        if (result.cancelled) {
            cmdbar_->set_status("Optimization cancelled");
        } else {
            last_error_detail_ = result.msg;
            std::string summary = result.msg;
            size_t nl = summary.find('\n');
            if (nl != std::string::npos) summary = summary.substr(0, nl);
            if (summary.size() > 110) summary = summary.substr(0, 107) + "...";
            summary += " (:err for details)";
            cmdbar_->set_warning(summary);
        }
        viewport_->redraw();
        return;
    }

    last_error_detail_.clear();
    if (opt_live_applied_) {
        history_.push(opt_base_mol_);
    } else {
        push_undo();
    }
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
    viewport_->redraw();
    cmdbar_->set_status(opt_status_prefix_ + " complete");
}

void App::opt_anim_cb(void* data) {
    auto* app = static_cast<App*>(data);

    app->apply_optimization_preview_if_ready();
    app->finish_optimization_if_ready();

    if (!app->opt_running_) return;

    static const char* spinner[] = {"|", "/", "-", "\\"};
    std::string status = app->opt_status_prefix_ + " running ";
    status += spinner[app->opt_anim_frame_ % 4];
    if (app->opt_last_preview_iter_ >= 0) {
        status += " step ";
        status += std::to_string(app->opt_last_preview_iter_);
    }
    status += "  (Esc to cancel)";
    app->cmdbar_->set_status(status);
    app->opt_anim_frame_++;
    Fl::repeat_timeout(0.18, opt_anim_cb, data);
}

void App::start_optimization(bool optimize_all, XtbMethod method, int charge, int mult,
                              const std::string& opt_level) {
    finish_optimization_if_ready();

    if (!edits_allowed()) return;
    if (mol_.empty()) {
        cmdbar_->set_warning("No molecule loaded");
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
        {
            std::lock_guard<std::mutex> lock(opt_preview_mutex_);
            opt_preview_mol_ = preview;
            opt_preview_iter_ = iter;
            opt_preview_ready_ = true;
        }
        Fl::awake();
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
    cmdbar_->set_status(opt_status_prefix_ + " starting...");
    Fl::remove_timeout(opt_anim_cb, this);
    Fl::add_timeout(0.05, opt_anim_cb, this);

    opt_thread_ = std::thread([this, snapshot, opts]() mutable {
        auto result = optimize_geometry(snapshot, opts);
        {
            std::lock_guard<std::mutex> lock(opt_mutex_);
            opt_result_ = std::move(result);
            opt_result_ready_ = true;
            opt_running_ = false;
        }
        Fl::awake();
    });
}

void App::ensure_error_window() {
    if (err_win_) return;

    auto* win = new Fl_Double_Window(920, 560, "xyzedit - last error");
    win->color(theme::fl_rgb(theme::BG_PANEL));
    win->size_range(520, 320);
    win->callback(
        [](Fl_Widget* w, void*) {
            w->hide();
        },
        nullptr);

    err_display_ = new Fl_Text_Display(10, 10, 900, 500);
    err_display_->box(FL_FLAT_BOX);
    err_display_->color(theme::fl_rgb(theme::BG_STATUSBAR));
    err_display_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    err_display_->textfont(FL_COURIER);
    err_display_->textsize(13);
    err_display_->wrap_mode(Fl_Text_Display::WRAP_AT_BOUNDS, 0);
    err_display_->scrollbar_width(14);

    err_buffer_ = new Fl_Text_Buffer();
    err_display_->buffer(err_buffer_);

    err_copy_btn_ = new Fl_Button(10, 520, 90, 28, "Copy");
    err_copy_btn_->callback(
        [](Fl_Widget*, void* data) {
            auto* app = static_cast<App*>(data);
            if (!app->last_error_detail_.empty()) {
                Fl::copy(app->last_error_detail_.c_str(),
                         static_cast<int>(app->last_error_detail_.size()), 1);
            }
        },
        this);

    err_close_btn_ = new Fl_Button(820, 520, 90, 28, "Close");
    err_close_btn_->callback(
        [](Fl_Widget*, void* data) {
            auto* app = static_cast<App*>(data);
            if (app->err_win_) app->err_win_->hide();
        },
        this);

    win->resizable(err_display_);
    win->end();
    err_win_.reset(win);
}

void App::show_error_window(const std::string& text) {
    ensure_error_window();
    if (!err_win_ || !err_buffer_) return;
    err_buffer_->text(text.c_str());
    err_display_->insert_position(0);
    err_display_->show_insert_position();
    err_win_->show();
    err_win_->take_focus();
}

void App::relayout() {
    int W = window_->w();
    int H = window_->h();

    constexpr int TOOLS_H = 28;
    constexpr int HELP_H = 90;
    constexpr int GEOM_H = 100;
    int sw = static_cast<int>(W * SIDEBAR_RATIO);
    int vw = W - sw;
    int vh = H - CMDBAR_H;
    int frag_h = vh - TOOLS_H - GEOM_H - HELP_H;
    if (frag_h < 100) frag_h = 100;

    int tools_y = frag_h;
    int geom_y = tools_y + TOOLS_H;
    int help_y = geom_y + GEOM_H;

    viewport_->resize(0, 0, vw, vh);
    frag_panel_->resize(vw, 0, sw, frag_h);
    tools_->resize(vw, tools_y, sw, TOOLS_H);
    geom_panel_->resize(vw, geom_y, sw, GEOM_H);
    help_box_->resize(vw, help_y, sw, HELP_H);
    cmdbar_->resize(0, H - CMDBAR_H, W, CMDBAR_H);
}

void App::open_file(const std::string& path) {
    try {
        // Try reading as multi-frame
        total_frames_ = count_xyz_frames(path);
        if (total_frames_ > 1) {
            frames_ = read_xyz_trajectory(path);
            frame_idx_ = 0;
            mol_ = frames_[0];
            char buf[128];
            snprintf(buf, sizeof(buf), "%d atoms, frame 1/%d, %s",
                     mol_.size(), total_frames_, path.c_str());
            cmdbar_->set_status(buf);
        } else {
            mol_ = read_xyz(path);
            frames_.clear();
            frame_idx_ = -1;
            total_frames_ = 1;
            char buf[128];
            snprintf(buf, sizeof(buf), "%d atoms, %s", mol_.size(), path.c_str());
            cmdbar_->set_status(buf);
        }
        filepath_ = path;
        history_.clear();
        last_merge_start_ = -1;
        last_merge_end_ = -1;
        viewport_->set_molecule(&mol_);
        update_title();
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        cmdbar_->set_warning(e.what());
    }
}

void App::save_file(const std::string& path) {
    // Warn if saving over a multi-frame trajectory file
    if (total_frames_ > 1 && path == filepath_) {
        int r = fl_choice("This file has %d frames. Saving will overwrite with single frame.\n"
                          "Continue?", "Cancel", "Save", nullptr, total_frames_);
        if (r == 0) return;
    }
    try {
        write_xyz(mol_, path);
        filepath_ = path;
        mol_.modified = false;
        update_title();
        cmdbar_->set_status("Written: " + path);
    } catch (const std::exception& e) {
        cmdbar_->set_warning(e.what());
    }
}

void App::update_title() {
    std::string title = "xyzedit";
    if (!filepath_.empty()) {
        title += " - " + filepath_;
        if (mol_.modified) title += " [modified]";
    }
    window_->copy_label(title.c_str());
}

void App::update_selection_info() {
    auto& sel = viewport_->selection;
    nudge_active_ = false;  // selection changed, reset nudge chain

    // Update geometry panel
    geom_panel_->update(mol_, sel);

    if (opt_running_) {
        if (sel.empty()) cmdbar_->set_info("");
        else {
            cmdbar_->set_info(format_selection_compact(mol_, sel));
        }
        return;
    }

    if (sel.empty()) {
        cmdbar_->set_info("");
        cmdbar_->set_status(filepath_.empty() ? "No file" : filepath_);
        return;
    }

    // Build selection label
    cmdbar_->set_info(format_selection_compact(mol_, sel));

    // Geometry info in status
    char buf[128];
    if (sel.size() == 2) {
        double d = mol_.distance(sel[0], sel[1]);
        snprintf(buf, sizeof(buf), "dist(%s%d-%s%d) = %.4f A",
                 mol_.atoms[sel[0]].symbol.c_str(), sel[0],
                 mol_.atoms[sel[1]].symbol.c_str(), sel[1], d);
        cmdbar_->set_status(buf);
    } else if (sel.size() == 3) {
        double a = mol_.angle(sel[0], sel[1], sel[2]);
        snprintf(buf, sizeof(buf), "angle(%s%d-%s%d-%s%d) = %.2f deg",
                 mol_.atoms[sel[0]].symbol.c_str(), sel[0],
                 mol_.atoms[sel[1]].symbol.c_str(), sel[1],
                 mol_.atoms[sel[2]].symbol.c_str(), sel[2], a);
        cmdbar_->set_status(buf);
    } else if (sel.size() == 4) {
        double t = mol_.torsion(sel[0], sel[1], sel[2], sel[3]);
        snprintf(buf, sizeof(buf), "torsion(%s%d-%s%d-%s%d-%s%d) = %.2f deg",
                 mol_.atoms[sel[0]].symbol.c_str(), sel[0],
                 mol_.atoms[sel[1]].symbol.c_str(), sel[1],
                 mol_.atoms[sel[2]].symbol.c_str(), sel[2],
                 mol_.atoms[sel[3]].symbol.c_str(), sel[3], t);
        cmdbar_->set_status(buf);
    } else if (sel.size() == 1) {
        auto& a = mol_.atoms[sel[0]];
        snprintf(buf, sizeof(buf), "%s%d  (%.4f, %.4f, %.4f)",
                 a.symbol.c_str(), sel[0], a.x, a.y, a.z);
        cmdbar_->set_status(buf);
    } else {
        snprintf(buf, sizeof(buf), "%zu atoms selected", sel.size());
        cmdbar_->set_status(buf);
    }
}

void App::push_undo() {
    history_.push(mol_);
}

void App::do_undo() {
    if (history_.undo(mol_)) {
        last_merge_start_ = -1;
        last_merge_end_ = -1;
        viewport_->selection.clear();
        geom_panel_->update(mol_, {});
        viewport_->redraw();
        update_title();
        cmdbar_->set_status("Undo");
        cmdbar_->set_info("");
    } else {
        cmdbar_->set_warning("Nothing to undo");
    }
}

void App::do_redo() {
    if (history_.redo(mol_)) {
        last_merge_start_ = -1;
        last_merge_end_ = -1;
        viewport_->selection.clear();
        geom_panel_->update(mol_, {});
        viewport_->redraw();
        update_title();
        cmdbar_->set_status("Redo");
        cmdbar_->set_info("");
    } else {
        cmdbar_->set_warning("Nothing to redo");
    }
}

static bool is_int(const std::string& s) {
    try { std::stoi(s); return true; } catch (...) { return false; }
}

void App::execute_command(const std::string& cmd_str) {
    try {
    // Local helper command: show last long error details.
    std::string local = cmd_str;
    local.erase(0, local.find_first_not_of(" \t"));
    while (!local.empty() && (local.back() == ' ' || local.back() == '\t')) local.pop_back();
    if (local == "err" || local == "error") {
        if (last_error_detail_.empty()) {
            cmdbar_->set_warning("No detailed error available");
        } else {
            show_error_window(last_error_detail_);
        }
        return;
    }

    auto cmd = parse_command(cmd_str);

    if (!cmd.error.empty()) {
        cmdbar_->set_warning(cmd.error);
        return;
    }

    if (opt_running_ && cmd.type != CmdType::HELP && cmd.type != CmdType::QUIT) {
        cmdbar_->set_warning("Optimization running - please wait");
        return;
    }

    // Commands that modify the molecule get undo pushed
    bool is_edit = (cmd.type == CmdType::DIST && cmd.args.size() >= 3) ||
                   (cmd.type == CmdType::ANGLE && cmd.args.size() >= 4) ||
                   (cmd.type == CmdType::TORSION && cmd.args.size() >= 5) ||
                   cmd.type == CmdType::DELETE || cmd.type == CmdType::BOND ||
                   cmd.type == CmdType::ADD_ATOM || cmd.type == CmdType::ADD_H;
    if (is_edit) push_undo();

    switch (cmd.type) {
        case CmdType::QUIT: {
            bool force = (!cmd.args.empty() && cmd.args[0] == "!");
            bool save_quit = (!cmd.args.empty() && cmd.args[0] == "wq");
            if (save_quit && !filepath_.empty()) save_file(filepath_);
            if (!force && !save_quit && mol_.modified) {
                cmdbar_->set_warning("Unsaved changes. Use :q! or :wq");
                break;
            }
            window_->hide();
            break;
        }

        case CmdType::WRITE:
            if (!cmd.args.empty()) {
                save_file(cmd.args[0]);
            } else if (!filepath_.empty()) {
                save_file(filepath_);
            } else {
                cmdbar_->set_warning("No filename. Use :w <filename>");
            }
            break;

        case CmdType::EDIT:
            open_file(cmd.args[0]);
            break;

        case CmdType::DIST: {
            int i = std::stoi(cmd.args[0]);
            int j = std::stoi(cmd.args[1]);
            if (cmd.args.size() == 3) {
                double val = std::stod(cmd.args[2]);
                auto result = mol_.set_distance(i, j, val);
                if (!result.ok) {
                    cmdbar_->set_warning(result.msg);
                } else {
                    viewport_->redraw();
                    update_title();
                    char buf[64];
                    snprintf(buf, sizeof(buf), "dist(%d-%d) = %.4f A", i, j,
                             mol_.distance(i, j));
                    cmdbar_->set_status(buf);
                }
            } else {
                char buf[64];
                snprintf(buf, sizeof(buf), "dist(%d-%d) = %.4f A", i, j,
                         mol_.distance(i, j));
                cmdbar_->set_status(buf);
            }
            // Select the atoms so +/- works immediately
            viewport_->selection = {i, j};
            viewport_->redraw();
            break;
        }

        case CmdType::ANGLE: {
            int i = std::stoi(cmd.args[0]);
            int j = std::stoi(cmd.args[1]);
            int k = std::stoi(cmd.args[2]);
            if (cmd.args.size() == 4) {
                double val = std::stod(cmd.args[3]);
                auto result = mol_.set_angle(i, j, k, val);
                if (!result.ok) {
                    cmdbar_->set_warning(result.msg);
                } else {
                    viewport_->redraw();
                    update_title();
                    char buf[64];
                    snprintf(buf, sizeof(buf), "angle(%d-%d-%d) = %.2f deg", i, j, k,
                             mol_.angle(i, j, k));
                    cmdbar_->set_status(buf);
                }
            } else {
                char buf[64];
                snprintf(buf, sizeof(buf), "angle(%d-%d-%d) = %.2f deg", i, j, k,
                         mol_.angle(i, j, k));
                cmdbar_->set_status(buf);
            }
            viewport_->selection = {i, j, k};
            viewport_->redraw();
            break;
        }

        case CmdType::TORSION: {
            int i = std::stoi(cmd.args[0]);
            int j = std::stoi(cmd.args[1]);
            int k = std::stoi(cmd.args[2]);
            int l = std::stoi(cmd.args[3]);
            if (cmd.args.size() == 5) {
                double val = std::stod(cmd.args[4]);
                auto result = mol_.set_torsion(i, j, k, l, val);
                if (!result.ok) {
                    cmdbar_->set_warning(result.msg);
                } else {
                    viewport_->redraw();
                    update_title();
                    char buf[64];
                    snprintf(buf, sizeof(buf), "torsion(%d-%d-%d-%d) = %.2f deg", i, j, k, l,
                             mol_.torsion(i, j, k, l));
                    cmdbar_->set_status(buf);
                }
            } else {
                char buf[64];
                snprintf(buf, sizeof(buf), "torsion(%d-%d-%d-%d) = %.2f deg", i, j, k, l,
                         mol_.torsion(i, j, k, l));
                cmdbar_->set_status(buf);
            }
            viewport_->selection = {i, j, k, l};
            viewport_->redraw();
            break;
        }

        case CmdType::DELETE: {
            auto& sel = viewport_->selection;
            std::vector<int> to_delete;
            if (!cmd.args.empty()) {
                for (auto& a : cmd.args) to_delete.push_back(std::stoi(a));
            } else {
                to_delete = sel;
            }
            if (to_delete.empty()) {
                cmdbar_->set_warning("No atoms selected");
                break;
            }
            std::sort(to_delete.rbegin(), to_delete.rend());
            for (int idx : to_delete) {
                mol_.remove_atom(idx);
            }
            viewport_->clear_selection();
            viewport_->redraw();
            update_title();
            char buf[64];
            snprintf(buf, sizeof(buf), "Deleted %zu atom(s)", to_delete.size());
            cmdbar_->set_status(buf);
            break;
        }

        case CmdType::BOND: {
            int i = std::stoi(cmd.args[0]);
            int j = std::stoi(cmd.args[1]);
            if (mol_.has_bond(i, j)) {
                mol_.remove_bond(i, j);
                cmdbar_->set_status("Bond removed");
            } else {
                mol_.add_bond(i, j);
                cmdbar_->set_status("Bond added");
            }
            viewport_->redraw();
            update_title();
            break;
        }

        case CmdType::ADD_ATOM: {
            std::string sym = cmd.args[0];
            int Z = element_number(sym);
            if (Z == 0) {
                cmdbar_->set_warning("Unknown element: " + sym);
                break;
            }

            // Generate saturated fragment via SMILES (CH4, NH3, H2O, etc.)
            // and enter merge mode - gives correct geometry from RDKit
            try {
                // Build SMILES for saturated atom: [CH4], [NH3], [OH2], etc.
                std::string smi = "[" + sym;
                auto get_val = [](int z) -> int {
                    switch (z) {
                        case 1: return 1; case 5: return 3; case 6: return 4;
                        case 7: return 3; case 8: return 2; case 9: return 1;
                        case 14: return 4; case 15: return 3; case 16: return 2;
                        case 17: return 1; case 35: return 1; case 53: return 1;
                        default: return 0;
                    }
                };
                int val = get_val(Z);
                if (val > 0) {
                    smi += "H" + std::to_string(val);
                }
                smi += "]";

#ifdef HAS_RDKIT
                frag_panel_->fragment = smiles_to_mol(smi);
#else
                // No RDKit: build saturated atom geometrically
                frag_panel_->fragment = Molecule{};
                frag_panel_->fragment.add_atom(Z, 0, 0, 0);
                auto gv = [](int z) -> int {
                    switch (z) {
                        case 5: return 3; case 6: return 4; case 7: return 3;
                        case 8: return 2; case 9: return 1; case 14: return 4;
                        case 15: return 3; case 16: return 2; case 17: return 1;
                        default: return 0;
                    }
                };
                int nh = gv(Z);
                for (int hh = 0; hh < nh; ++hh)
                    add_hydrogens_geom(frag_panel_->fragment, {0});
#endif
                // Hot atom = the heavy atom (find it)
                frag_panel_->hot_atom = 0;
                for (int i = 0; i < frag_panel_->fragment.size(); ++i) {
                    if (frag_panel_->fragment.atoms[i].Z == Z) {
                        frag_panel_->hot_atom = i;
                        break;
                    }
                }
                frag_panel_->auto_pick_expendable();

                if (cmd.args.size() >= 2) {
                    // Immediate merge to specified atom
                    int bond_to = std::stoi(cmd.args[1]);
                    if (bond_to < 0 || bond_to >= mol_.size()) {
                        cmdbar_->set_warning("Invalid atom index");
                        break;
                    }
                    push_undo();
                    auto result = merge_fragment(mol_, frag_panel_->fragment,
                                                 bond_to, frag_panel_->hot_atom,
                                                 frag_panel_->expendable_h);
                    if (!result.ok) {
                        cmdbar_->set_warning(result.msg);
                    } else {
                        last_merge_start_ = result.new_bond_start;
                        last_merge_end_ = result.new_bond_end;
                        viewport_->redraw();
                        update_title();
                        cmdbar_->set_status("Added " + sym);
                    }
                } else {
                    // Interactive: click to place
                    merge_pending_ = true;
                    viewport_->clear_selection();
                    cmdbar_->set_status("Click atom to replace with " + sym + " (Esc to cancel)");
                }
            } catch (const std::exception& e) {
                cmdbar_->set_warning(e.what());
            }
            break;
        }

        case CmdType::ADD_H: {
            // :ah [i...] - add H. Uses args as indices, or selection if none.
            std::vector<int> targets;
            for (auto& x : cmd.args) {
                if (is_int(x)) targets.push_back(std::stoi(x));
            }
            if (targets.empty()) targets = viewport_->selection;
            if (targets.empty()) { cmdbar_->set_warning("Select atom(s) or give indices"); break; }
            push_undo();
            int added = add_hydrogens_geom(mol_, targets);
            viewport_->redraw();
            update_title();
            char buf[32];
            snprintf(buf, sizeof(buf), ":ah - added %d H", added);
            cmdbar_->set_status(buf);
            break;
        }

        case CmdType::DEL_H: {
            // :dh [i...] - remove 1 terminal H per atom. Uses args or selection.
            std::vector<int> targets;
            for (auto& x : cmd.args) {
                if (is_int(x)) targets.push_back(std::stoi(x));
            }
            if (targets.empty()) targets = viewport_->selection;
            if (targets.empty()) { cmdbar_->set_warning("Select atom(s) or give indices"); break; }
            push_undo();
            int removed = 0;
            std::vector<int> parents;
            for (int idx : targets) {
                if (idx < 0 || idx >= mol_.size()) continue;
                int target = idx;
                if (mol_.atoms[idx].Z == 1 && !mol_.adj[idx].empty())
                    target = mol_.adj[idx][0];
                for (int nb : mol_.adj[target]) {
                    if (mol_.atoms[nb].Z == 1 && mol_.adj[nb].size() == 1) {
                        mol_.remove_atom(nb);
                        if (target > nb) target--;
                        parents.push_back(target);
                        removed++;
                        break;
                    }
                }
            }
            redistribute_hydrogens(mol_, parents);
            viewport_->clear_selection();
            viewport_->redraw();
            update_title();
            char buf2[32];
            snprintf(buf2, sizeof(buf2), ":dh - removed %d H", removed);
            cmdbar_->set_status(buf2);
            break;
        }

        case CmdType::CHANGE: {
            // :c sym [i] - change element. If no i, use selection.
            std::string sym = cmd.args[0];
            int Z = element_number(sym);
            if (Z == 0) { cmdbar_->set_warning("Unknown element: " + sym); break; }

            std::vector<int> targets;
            if (cmd.args.size() >= 2) {
                targets.push_back(std::stoi(cmd.args[1]));
            } else {
                targets = viewport_->selection;
            }
            if (targets.empty()) { cmdbar_->set_warning("Select atom(s) or give index"); break; }

            push_undo();
            for (int idx : targets) {
                if (idx >= 0 && idx < mol_.size()) {
                    mol_.atoms[idx].Z = Z;
                    mol_.atoms[idx].symbol = element_symbol(Z);
                }
            }
            mol_.modified = true;
            viewport_->redraw();
            update_title();
            cmdbar_->set_status(":c " + sym + " - changed " + std::to_string(targets.size()) + " atom(s)");
            break;
        }

        case CmdType::HOT: {
            if (frag_panel_->fragment.empty()) {
                cmdbar_->set_warning("No fragment loaded");
                break;
            }
            auto& frag = frag_panel_->fragment;

            if (cmd.args.empty()) {
                // :h - cycle expendable H on current hot atom
                int ha = frag_panel_->hot_atom;
                if (ha < 0 || ha >= frag.size()) { cmdbar_->set_warning("No hot atom set"); break; }
                std::vector<int> term_h;
                for (int nb : frag.adj[ha]) {
                    if (frag.atoms[nb].Z == 1 && frag.adj[nb].size() == 1)
                        term_h.push_back(nb);
                }
                if (term_h.empty()) { cmdbar_->set_warning("No H to cycle"); break; }
                int cur = -1;
                for (int i = 0; i < static_cast<int>(term_h.size()); ++i) {
                    if (term_h[i] == frag_panel_->expendable_h) { cur = i; break; }
                }
                frag_panel_->expendable_h = term_h[(cur + 1) % term_h.size()];
            } else {
                // :h i - set hot atom
                int idx = std::stoi(cmd.args[0]);
                if (idx < 0 || idx >= frag.size()) {
                    cmdbar_->set_warning("Invalid fragment atom index");
                    break;
                }
                frag_panel_->hot_atom = idx;
                frag_panel_->auto_pick_expendable();
            }

            // Update fragment viewer + display
            merge_pending_ = true;
            viewport_->clear_selection();
            frag_panel_->refresh_view();

            char buf[80];
            int ha = frag_panel_->hot_atom;
            int eh = frag_panel_->expendable_h;
            if (eh >= 0) {
                snprintf(buf, sizeof(buf), "Hot: %s%d, removes H%d - :h to cycle, :m i to merge",
                         frag.atoms[ha].symbol.c_str(), ha, eh);
            } else {
                snprintf(buf, sizeof(buf), "Hot: %s%d - :m i to merge",
                         frag.atoms[ha].symbol.c_str(), ha);
            }
            cmdbar_->set_status(buf);
            break;
        }

        case CmdType::MERGE: {
            if (frag_panel_->fragment.empty()) {
                cmdbar_->set_warning("No fragment loaded. Use :smi or :add first");
                break;
            }
            if (cmd.args.empty() && !mol_.empty()) {
                cmdbar_->set_warning("Usage: :m i (molecule not empty)");
                break;
            }
            if (mol_.empty()) {
                // Empty canvas - place fragment directly
                push_undo();
                mol_ = frag_panel_->fragment;
                frag_panel_->fragment = Molecule{};
                merge_pending_ = false;
                viewport_->set_molecule(&mol_);
                viewport_->clear_selection();
                update_title();
                cmdbar_->set_status("Placed fragment");
                break;
            }
            if (frag_panel_->hot_atom < 0) {
                cmdbar_->set_warning("No hot atom set. Use :hot i");
                break;
            }
            int target = -1;
            if (!cmd.args.empty()) target = std::stoi(cmd.args[0]);
            else if (!viewport_->selection.empty()) target = viewport_->selection[0];
            else {
                cmdbar_->set_warning("Usage: :m [i] (or select target atom)");
                break;
            }
            if (target < 0 || target >= mol_.size()) {
                cmdbar_->set_warning("Invalid target atom index");
                break;
            }
            push_undo();
            auto result = merge_fragment(mol_, frag_panel_->fragment,
                                         target, frag_panel_->hot_atom,
                                         frag_panel_->expendable_h);
            if (!result.ok) {
                cmdbar_->set_warning(result.msg);
            } else {
                merge_pending_ = false;
                last_merge_start_ = result.new_bond_start;
                last_merge_end_ = result.new_bond_end;
                viewport_->selection.clear();
                for (int i = result.new_bond_start; i <= result.new_bond_end; ++i)
                    viewport_->selection.push_back(i);
                viewport_->redraw();
                update_selection_info();
                update_title();
                char buf[64];
                snprintf(buf, sizeof(buf), "Merged: %d new atoms (selected)",
                         result.new_bond_end - result.new_bond_start + 1);
                cmdbar_->set_status(buf);
            }
            break;
        }

        case CmdType::SMILES: {
#ifndef HAS_RDKIT
            cmdbar_->set_warning("No RDKit - :smi unavailable. Use XYZ fragments.");
            break;
#else
            std::string smi;
            for (auto& a : cmd.args) smi += a;
            try {
                frag_panel_->fragment = smiles_to_mol(smi);
                frag_panel_->hot_atom = 0;
                for (int i = 0; i < frag_panel_->fragment.size(); ++i)
                    if (frag_panel_->fragment.atoms[i].Z != 1)
                        { frag_panel_->hot_atom = i; break; }
                frag_panel_->auto_pick_expendable();
                frag_panel_->refresh_view();
                merge_pending_ = true;
                viewport_->clear_selection();
                char buf[64];
                snprintf(buf, sizeof(buf), "%d atoms - click target to merge",
                         frag_panel_->fragment.size());
                cmdbar_->set_status(buf);
            } catch (const std::exception& e) {
                cmdbar_->set_warning(e.what());
            }
            break;
#endif  // HAS_RDKIT
        }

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
                cmdbar_->set_warning("Usage: :o [all] [gfn2] [c=N] [m=N] [l=loose]");
                break;
            }
            start_optimization(optimize_all, method, opt_charge, opt_mult, opt_level);
            break;
        }

        case CmdType::NEXT: {
            if (frame_idx_ < 0 || frames_.empty()) {
                cmdbar_->set_warning("Not a multi-frame file");
                break;
            }
            if (frame_idx_ >= static_cast<int>(frames_.size()) - 1) {
                cmdbar_->set_warning("Last frame");
                break;
            }
            frame_idx_++;
            mol_ = frames_[frame_idx_];
            history_.clear();
            last_merge_start_ = -1;
            last_merge_end_ = -1;
            viewport_->set_molecule(&mol_);
            update_title();
            char nbuf[64];
            snprintf(nbuf, sizeof(nbuf), "Frame %d/%d", frame_idx_ + 1, total_frames_);
            cmdbar_->set_status(nbuf);
            break;
        }

        case CmdType::PREV: {
            if (frame_idx_ < 0 || frames_.empty()) {
                cmdbar_->set_warning("Not a multi-frame file");
                break;
            }
            if (frame_idx_ <= 0) {
                cmdbar_->set_warning("First frame");
                break;
            }
            frame_idx_--;
            mol_ = frames_[frame_idx_];
            history_.clear();
            last_merge_start_ = -1;
            last_merge_end_ = -1;
            viewport_->set_molecule(&mol_);
            update_title();
            char pbuf[64];
            snprintf(pbuf, sizeof(pbuf), "Frame %d/%d", frame_idx_ + 1, total_frames_);
            cmdbar_->set_status(pbuf);
            break;
        }

        case CmdType::INVERT: {
            // :inv [i] - invert stereocenter by swapping two substituent subtrees
            int center = -1;
            if (!cmd.args.empty()) {
                center = std::stoi(cmd.args[0]);
            } else if (!viewport_->selection.empty()) {
                center = viewport_->selection[0];
            }
            if (center < 0 || center >= mol_.size()) {
                cmdbar_->set_warning("Select or specify a stereocenter");
                break;
            }
            auto& nbrs = mol_.adj[center];
            if (nbrs.size() < 3) {
                cmdbar_->set_warning("Not a stereocenter (< 3 bonds)");
                break;
            }

            // Find two smallest non-ring substituents to swap
            struct Sub { int idx; int size; };
            std::vector<Sub> candidates;
            for (int n : nbrs) {
                if (!mol_.in_same_ring(center, n)) {
                    int sz = static_cast<int>(mol_.downstream(center, n).size());
                    candidates.push_back({n, sz});
                }
            }
            // Sort by subtree size - swap the two smallest
            std::sort(candidates.begin(), candidates.end(),
                      [](const Sub& a, const Sub& b) { return a.size < b.size; });
            if (candidates.size() < 2) {
                cmdbar_->set_warning("Cannot invert - need 2 non-ring substituents");
                break;
            }

            int na = candidates[0].idx;
            int nb = candidates[1].idx;

            push_undo();
            // Reflect both subtrees through the plane bisecting A-B at the center.
            // Preserves all bond angles and lengths.
            auto tree_a = mol_.downstream(center, na);
            auto tree_b = mol_.downstream(center, nb);

            Vec3 pc{mol_.atoms[center].x, mol_.atoms[center].y, mol_.atoms[center].z};
            Vec3 pa{mol_.atoms[na].x, mol_.atoms[na].y, mol_.atoms[na].z};
            Vec3 pb{mol_.atoms[nb].x, mol_.atoms[nb].y, mol_.atoms[nb].z};
            Vec3 normal = (pa - pb).normalized();

            // Reflect atom through plane: p' = p - 2 * dot(p - pc, n) * n
            auto reflect = [&](int idx) {
                Vec3 p{mol_.atoms[idx].x, mol_.atoms[idx].y, mol_.atoms[idx].z};
                Vec3 d = p - pc;
                double proj = d.dot(normal);
                mol_.atoms[idx].x -= 2 * proj * normal.x;
                mol_.atoms[idx].y -= 2 * proj * normal.y;
                mol_.atoms[idx].z -= 2 * proj * normal.z;
            };

            for (int idx : tree_a) reflect(idx);
            for (int idx : tree_b) reflect(idx);

            mol_.modified = true;
            viewport_->redraw();
            update_title();
            char ibuf[64];
            snprintf(ibuf, sizeof(ibuf), ":inv %d - swapped subtrees at %s%d and %s%d",
                     center, mol_.atoms[na].symbol.c_str(), na,
                     mol_.atoms[nb].symbol.c_str(), nb);
            cmdbar_->set_status(ibuf);
            break;
        }

        case CmdType::SELECT: {
            for (auto& a : cmd.args) {
                int idx = std::stoi(a);
                if (idx < 0 || idx >= mol_.size()) continue;
                auto it = std::find(viewport_->selection.begin(),
                                    viewport_->selection.end(), idx);
                if (it != viewport_->selection.end()) {
                    viewport_->selection.erase(it);
                } else {
                    viewport_->selection.push_back(idx);
                }
            }
            viewport_->redraw();
            update_selection_info();
            break;
        }

        case CmdType::HELP:
            cmdbar_->set_status(
                ":d :a :t :b :s :c :ah :dh :del :add :smi :h :m :o :err :w :e :n :p :q");
            break;

        default:
            cmdbar_->set_warning("Not yet implemented");
            break;
    }
    } catch (const std::exception& e) {
        cmdbar_->set_warning(e.what());
    }
}

void App::viewport_cb(Fl_Widget*, void* data) {
    auto* app = static_cast<App*>(data);
    auto& sel = app->viewport_->selection;

    // Empty canvas + fragment loaded: click anywhere to place
    if (app->mol_.empty() && !app->frag_panel_->fragment.empty()) {
        if (!app->edits_allowed()) return;
        app->push_undo();
        app->mol_ = app->frag_panel_->fragment;
        app->frag_panel_->fragment = Molecule{};
        app->merge_pending_ = false;
        app->viewport_->set_molecule(&app->mol_);
        app->viewport_->clear_selection();
        app->update_title();
        app->cmdbar_->set_status("Placed fragment");
        return;
    }

    // Auto-merge: hot atom picked, user clicked atom in main viewport
    if (app->merge_pending_ && !sel.empty()) {
        if (!app->edits_allowed()) return;
        app->merge_pending_ = false;
        int target = sel.back();
        if (app->frag_panel_->fragment.empty()) {
            app->cmdbar_->set_warning("No fragment loaded");
        } else {
            app->push_undo();
            auto result = merge_fragment(app->mol_, app->frag_panel_->fragment,
                                         target, app->frag_panel_->hot_atom,
                                         app->frag_panel_->expendable_h);
            if (!result.ok) {
                app->cmdbar_->set_warning(result.msg);
            } else {
                app->last_merge_start_ = result.new_bond_start;
                app->last_merge_end_ = result.new_bond_end;
                app->viewport_->clear_selection();
                app->viewport_->redraw();
                app->update_title();
                char buf[64];
                snprintf(buf, sizeof(buf), "Merged: %d new atoms",
                         result.new_bond_end - result.new_bond_start + 1);
                app->cmdbar_->set_status(buf);
            }
        }
        return;
    }

    // Mode tool: handle click on atom
    if (app->mode_ != Mode::NONE && !sel.empty()) {
        int clicked = sel.back();
        app->handle_mode_click(clicked);
        return;
    }

    app->update_selection_info();
}

void App::window_cb(Fl_Widget*, void* data) {
    auto* app = static_cast<App*>(data);
    if (app->mol_.modified) {
        int r = fl_choice("Unsaved changes. Quit anyway?", "Cancel", "Quit", nullptr);
        if (r == 0) return;
    }
    app->window_->hide();
}

void App::set_mode(Mode m, int Z, Fl_Button* btn) {
    if (opt_running_ && m != Mode::NONE) {
        cmdbar_->set_warning("Optimization running - please wait");
        return;
    }

    // Deactivate previous mode button
    if (active_mode_btn_) {
        active_mode_btn_->color(theme::fl_rgb(theme::BG_TOOLBAR));
        active_mode_btn_->redraw();
    }

    // Toggle off if clicking the same mode
    if (mode_ == m && m != Mode::NONE) {
        mode_ = Mode::NONE;
        mode_element_ = 0;
        active_mode_btn_ = nullptr;
        merge_pending_ = false;
        cmdbar_->set_status(filepath_.empty() ? "No file" : filepath_);
        return;
    }

    mode_ = m;
    mode_element_ = Z;
    merge_pending_ = false;
    active_mode_btn_ = btn;

    // Highlight active button
    if (btn) {
        btn->color(theme::fl_rgb(theme::SELECTION_COLOR));
        btn->redraw();
    }

    // Status message
    switch (m) {
        case Mode::DEL:
            cmdbar_->set_status("DEL: click atoms to delete (Esc to exit)");
            break;
        case Mode::BOND: {
            viewport_->clear_selection();
            cmdbar_->set_status("BOND: click 2 atoms to toggle bond (Esc to exit)");
            break;
        }
        case Mode::ADD_H:
            cmdbar_->set_status("+H: click atoms to add H (Esc to exit)");
            break;
        case Mode::DEL_H:
            cmdbar_->set_status("-H: click atoms to remove H (Esc to exit)");
            break;
        case Mode::ADD_ELEMENT:
            cmdbar_->set_status("ADD " + element_symbol(Z) +
                                ": click atom to attach (Esc to exit)");
            break;
        case Mode::CHANGE_ELEMENT:
            cmdbar_->set_status("CHG: click atom, then type element (Esc to exit)");
            break;
        default:
            break;
    }
}

void App::handle_mode_click(int atom_idx) {
    if (!edits_allowed()) return;
    if (atom_idx < 0 || atom_idx >= mol_.size()) return;

    switch (mode_) {
        case Mode::DEL: {
            push_undo();
            char echo[32];
            snprintf(echo, sizeof(echo), ":del %d", atom_idx);
            mol_.remove_atom(atom_idx);
            viewport_->selection.clear();
            viewport_->redraw();
            update_title();
            cmdbar_->set_status(echo);
            break;
        }

        case Mode::BOND: {
            auto& sel = viewport_->selection;
            if (sel.size() == 2) {
                push_undo();
                int i = sel[0], j = sel[1];
                if (mol_.has_bond(i, j)) {
                    mol_.remove_bond(i, j);
                    cmdbar_->set_status("BOND: removed - click 2 more");
                } else {
                    mol_.add_bond(i, j);
                    cmdbar_->set_status("BOND: added - click 2 more");
                }
                sel.clear();
                viewport_->redraw();
                update_title();
            }
            // If only 1 selected, wait for second click (normal selection)
            break;
        }

        case Mode::ADD_H: {
            push_undo();
            int added = add_hydrogens_geom(mol_, {atom_idx});
            viewport_->selection.clear();
            viewport_->redraw();
            update_title();
            char buf[32];
            snprintf(buf, sizeof(buf), "+H: added %d H - click more", added);
            cmdbar_->set_status(buf);
            break;
        }

        case Mode::DEL_H: {
            // Remove one terminal H from clicked atom, redistribute remaining
            int target = atom_idx;
            if (mol_.atoms[atom_idx].Z == 1 && !mol_.adj[atom_idx].empty()) {
                target = mol_.adj[atom_idx][0];
            }
            bool found = false;
            for (int nb : mol_.adj[target]) {
                if (mol_.atoms[nb].Z == 1 && mol_.adj[nb].size() == 1) {
                    push_undo();
                    mol_.remove_atom(nb);
                    if (target > nb) target--;
                    redistribute_hydrogens(mol_, {target});
                    found = true;
                    break;
                }
            }
            viewport_->selection.clear();
            viewport_->redraw();
            update_title();
            if (found) cmdbar_->set_status("-H: removed - click more");
            else cmdbar_->set_warning("-H: no terminal H on this atom");
            break;
        }

        case Mode::ADD_ELEMENT: {
            // Generate saturated fragment and merge at clicked atom
            push_undo();
            try {
                auto get_val = [](int z) -> int {
                    switch (z) {
                        case 5: return 3; case 6: return 4; case 7: return 3;
                        case 8: return 2; case 9: return 1; case 14: return 4;
                        case 15: return 3; case 16: return 2; case 17: return 1;
                        default: return 0;
                    }
                };
                std::string smi = "[" + element_symbol(mode_element_);
                int val = get_val(mode_element_);
                if (val > 0) smi += "H" + std::to_string(val);
                smi += "]";
#ifdef HAS_RDKIT
                auto frag = smiles_to_mol(smi);
#else
                Molecule frag;
                frag.add_atom(mode_element_, 0, 0, 0);
                int nval = get_val(mode_element_);
                for (int hh = 0; hh < nval; ++hh)
                    add_hydrogens_geom(frag, {0});
#endif
                int hot = 0;
                for (int i = 0; i < frag.size(); ++i)
                    if (frag.atoms[i].Z == mode_element_) { hot = i; break; }
                auto result = merge_fragment(mol_, frag, atom_idx, hot);
                if (result.ok) {
                    last_merge_start_ = result.new_bond_start;
                    last_merge_end_ = result.new_bond_end;
                    viewport_->selection.clear();
                    viewport_->redraw();
                    update_title();
                    cmdbar_->set_status("ADD " + element_symbol(mode_element_) +
                                        ": placed - click more");
                } else {
                    cmdbar_->set_warning(result.msg);
                }
            } catch (const std::exception& e) {
                cmdbar_->set_warning(e.what());
            }
            break;
        }

        case Mode::CHANGE_ELEMENT: {
            // Change the clicked atom's element to mode_element_
            if (mode_element_ > 0) {
                push_undo();
                mol_.atoms[atom_idx].Z = mode_element_;
                mol_.atoms[atom_idx].symbol = element_symbol(mode_element_);
                mol_.modified = true;
                viewport_->redraw();
                update_title();
                cmdbar_->set_status("Changed atom " + std::to_string(atom_idx) +
                                    " to " + element_symbol(mode_element_));
            }
            break;
        }

        default:
            break;
    }
}

void App::btn_cb(Fl_Widget* w, void* data) {
    auto* app = static_cast<App*>(data);
    auto* btn = dynamic_cast<Fl_Button*>(w);
    std::string lbl = w->label() ? w->label() : "";

    if (lbl == "Open") {
        app->set_mode(Mode::NONE);
        Fl_Native_File_Chooser fc;
        fc.title("Open XYZ file");
        fc.type(Fl_Native_File_Chooser::BROWSE_FILE);
        fc.filter("XYZ Files\t*.xyz");
        if (fc.show() == 0) app->open_file(fc.filename());
    } else if (lbl == "Save") {
        if (!app->filepath_.empty()) {
            app->save_file(app->filepath_);
        } else {
            Fl_Native_File_Chooser fc;
            fc.title("Save XYZ file");
            fc.type(Fl_Native_File_Chooser::BROWSE_SAVE_FILE);
            fc.filter("XYZ Files\t*.xyz");
            if (fc.show() == 0) app->save_file(fc.filename());
        }
    } else if (lbl == "Del") {
        app->set_mode(Mode::DEL, 0, btn);
    } else if (lbl == "Bond") {
        app->set_mode(Mode::BOND, 0, btn);
    } else if (lbl == "+H") {
        app->set_mode(Mode::ADD_H, 0, btn);
    } else if (lbl == "-H") {
        app->set_mode(Mode::DEL_H, 0, btn);
    } else if (lbl == "Undo") {
        app->do_undo();
    } else if (lbl == "Redo") {
        app->do_redo();
    }
}

}  // namespace xyzedit
