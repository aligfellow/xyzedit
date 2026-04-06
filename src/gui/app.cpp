#include "gui/app.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/fl_ask.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iostream>

#include "core/fragments.h"
#include "core/help_text.h"
#include "core/paths.h"
#include "core/selection.h"
#include "gui/theme.h"

namespace xyzedit {

// Help box that renders HELP_SECTIONS in columns, adapting to available space
class HelpBox : public Fl_Widget {
public:
    HelpBox(int x, int y, int w, int h) : Fl_Widget(x, y, w, h) {}
    void draw() override {
        fl_rectf(x(), y(), w(), h(), theme::fl_rgb(theme::BG_STATUSBAR));

        auto L = compute_help_layout(w(), h() - 8);
        int max_y = y() + h() - 2;
        int base_x = x() + 6;
        int hx = base_x;
        int hy = y() + L.head_sz + 2;
        int col = 0;

        auto next_col = [&]() {
            if (col == 0) { col = 1; hx = base_x + L.col_w; hy = y() + L.head_sz + 2; }
        };

        uint32_t body_col = ((theme::TEXT_PRIMARY & 0xFEFEFE) >> 1) +
                            ((theme::TEXT_DIM & 0xFEFEFE) >> 1);

        for (int s = 0; s < HELP_SECTION_COUNT; ++s) {
            if (s > 0) hy += 3;
            if (hy + L.head_line_h + L.line_h > max_y) next_col();
            if (hy + L.head_line_h > max_y) continue;

            fl_font(FL_COURIER_BOLD, L.head_sz);
            fl_color(theme::fl_rgb(theme::TEXT_PRIMARY));
            fl_draw(HELP_SECTIONS[s].heading, hx, hy);
            hy += L.head_line_h;

            fl_font(FL_COURIER, L.body_sz);
            fl_color(theme::fl_rgb(body_col));
            for (int j = 0; HELP_SECTIONS[s].lines[j]; ++j) {
                if (hy + L.line_h > max_y) next_col();
                if (hy + L.line_h > max_y) break;
                fl_draw(HELP_SECTIONS[s].lines[j], hx + 4, hy);
                hy += L.line_h;
            }
        }
    }
};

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

    int vy = 0;
    int vh = 700 - CMDBAR_H;
    int sw = static_cast<int>(900 * SIDEBAR_RATIO);
    int vw = 900 - sw;
    viewport_ = new MolViewport(0, vy, vw, vh);
    viewport_->callback(viewport_cb, this);

    viewport_->on_key = [this](int key) {
        if (opt.running && key != ':' && key != 'h' && key != FL_Escape) {
            set_warning("Optimization running - please wait");
            return;
        }
        if (key == FL_Escape) {
            if (opt.running) {
                opt.cancel.store(true, std::memory_order_release);
                set_status("Cancelling optimization...");
            } else {
                clear_selection();
                update_selection_info();
                merge_pending = false;
            }
        } else if (key == ':') {
            cmdbar_->activate_command();
        } else if (key == ('z' | 0x1000)) {
            do_undo();
        } else if (key == ('y' | 0x1000)) {
            do_redo();
        } else if (key == 'z') {
            std::cout << mol.size() << "\n" << filepath << "\n";
            for (auto& a : mol.atoms)
                std::cout << a.symbol << "    " << a.x << "    " << a.y << "    " << a.z << "\n";
            std::cout << std::flush;
            set_status("XYZ printed to stdout");
        } else if (key == 'g') {
            viewport_->selection = grow_selection(mol, viewport_->selection, 1);
            viewport_->redraw();
            update_selection_info();
        } else if (key == 'G') {
            viewport_->selection = grow_selection(mol, viewport_->selection, -1);
            viewport_->redraw();
            update_selection_info();
        } else if (key == 'h') {
            set_status(": cmd | R/Shift+L box | L/M rotate | g/G grow/shrink | /\\ zoom | wasd pan | n b l z");
        } else if (key == '+' || key == '-') {
            auto& sel = viewport_->selection;
            double sign = (key == '+') ? 1.0 : -1.0;
            if (!nudge_active_) { push_undo(); nudge_active_ = true; }
            if (sel.size() == 2) {
                double d = mol.distance(sel[0], sel[1]) + sign * 0.05;
                if (d > 0.3) {
                    mol.set_distance(sel[0], sel[1], d);
                    redraw(); update_title();
                    set_status(format_geometry(sel));
                }
            } else if (sel.size() == 3) {
                double a = mol.angle(sel[0], sel[1], sel[2]) + sign * 5.0;
                a = std::clamp(a, 0.5, 179.5);
                mol.set_angle(sel[0], sel[1], sel[2], a);
                redraw(); update_title();
                set_status(format_geometry(sel));
            } else if (sel.size() == 4) {
                double t = mol.torsion(sel[0], sel[1], sel[2], sel[3]) + sign * 5.0;
                mol.set_torsion(sel[0], sel[1], sel[2], sel[3], t);
                redraw(); update_title();
                set_status(format_geometry(sel));
            }
        }
    };

    // Sidebar: FragPanel (40%) + toolbar (28px) + help (fills rest)
    constexpr int TOOLS_H = 28;
    int frag_h = static_cast<int>(vh * FRAG_HEIGHT_RATIO);
    frag_panel_ = new FragPanel(vw, vy, sw, frag_h, resolve_data_dir("data/fragments"));
    frag_panel_->set_host(this);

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
        mk(26, "+H"); mk(26, "-H"); mk(32, "Del");
        mk(28, "Inv"); mk(38, "Bond"); mk(32, "Edit");
    }
    tools_->end();

    int help_y = tools_y + TOOLS_H;
    int help_h = vh - frag_h - TOOLS_H;
    help_box_ = new HelpBox(vw, help_y, sw, help_h);

    cmdbar_ = new CommandBar(0, 700 - CMDBAR_H, 900, CMDBAR_H);
    cmdbar_->on_command = [this](const std::string& cmd) { execute_command(cmd); };

    window_->resizable(window_.get());
    window_->size_range(600, 400);
    window_->end();

    // Find file arg (skip flags)
    for (int i = 1; i < argc; ++i) {
        if (argv[i][0] != '-') { open_file(argv[i]); break; }
    }
    if (filepath.empty()) set_status("xyzedit - :e file to open, :help for commands");
}

App::~App() {
    Fl::remove_timeout(opt_anim_cb, this);
}

int App::run() {
    window_->show();
    return Fl::run();
}

// --- AppHost virtual overrides ---

void App::set_status(const std::string& s) { cmdbar_->set_status(s); }
void App::set_warning(const std::string& s) { cmdbar_->set_warning(s); }
void App::redraw() { viewport_->redraw(); }

void App::update_title() {
    std::string title = "xyzedit";
    if (!filepath.empty()) {
        title += " - " + filepath;
        if (mol.modified) title += " [modified]";
    }
    window_->copy_label(title.c_str());
}

void App::set_selection(const std::vector<int>& sel) {
    viewport_->selection = sel;
    viewport_->redraw();
}

std::vector<int> App::get_selection() { return viewport_->selection; }
void App::clear_selection() { viewport_->clear_selection(); }
void App::quit() { window_->hide(); }

void App::on_fragment_loaded() { frag_panel_->load_fragment_view(); }
void App::on_fragment_changed() { frag_panel_->refresh_view(); }
void App::on_frame_changed() { viewport_->set_molecule(&mol); }

bool App::confirm_overwrite_multiframe() {
    return fl_choice("This file has %d frames. Saving will overwrite with single frame.\n"
                     "Continue?", "Cancel", "Save", nullptr, total_frames) != 0;
}

// --- Optimization ---

void App::opt_anim_cb(void* data) {
    auto* app = static_cast<App*>(data);
    app->handle_opt_tick();

    if (!app->opt.running) return;

    static const char* spinner[] = {"|", "/", "-", "\\"};
    std::string status = app->opt.status_prefix + " running ";
    status += spinner[app->opt.anim_frame % 4];
    if (app->opt.last_preview_iter >= 0) {
        status += " step ";
        status += std::to_string(app->opt.last_preview_iter);
    }
    status += "  (Esc to cancel)";
    app->set_status(status);
    app->opt.anim_frame++;
    Fl::repeat_timeout(0.18, opt_anim_cb, data);
}

void App::start_optimization(bool optimize_all, XtbMethod method, int charge, int mult,
                              const std::string& opt_level) {
    handle_opt_tick();  // finalize any pending result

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

    opt.start(mol, std::move(opts), []() { Fl::awake(); });
    Fl::remove_timeout(opt_anim_cb, this);
    Fl::add_timeout(0.05, opt_anim_cb, this);
}

// --- Layout ---

void App::relayout() {
    int W = window_->w(), H = window_->h();
    constexpr int TOOLS_H = 28;
    int sw = static_cast<int>(W * SIDEBAR_RATIO);
    int vw = W - sw, vh = H - CMDBAR_H;
    int frag_h = std::max(static_cast<int>(vh * 0.4), 100);
    int tools_y = frag_h;
    int help_y = tools_y + TOOLS_H;

    viewport_->resize(0, 0, vw, vh);
    frag_panel_->resize(vw, 0, sw, frag_h);
    tools_->resize(vw, tools_y, sw, TOOLS_H);
    help_box_->resize(vw, help_y, sw, vh - frag_h - TOOLS_H);
    cmdbar_->resize(0, H - CMDBAR_H, W, CMDBAR_H);
}

std::vector<int> App::current_partial_scope() const { return viewport_->selection; }

void App::update_selection_info() {
    auto& sel = viewport_->selection;
    nudge_active_ = false;

    if (sel.empty()) {
        cmdbar_->set_info("");
        if (!opt.running) set_status(filepath.empty() ? "No file" : filepath);
        return;
    }

    cmdbar_->set_info(format_selection_compact(mol, sel));
    if (!opt.running) set_status(format_geometry(sel));
}

// --- FLTK callbacks ---

void App::viewport_cb(Fl_Widget*, void* data) {
    auto* app = static_cast<App*>(data);
    auto& sel = app->viewport_->selection;

    if (app->mol.empty() && !app->fragment.empty()) {
        if (!app->edits_allowed()) return;
        app->push_undo();
        app->mol = app->fragment;
        app->fragment = Molecule{};
        app->merge_pending = false;
        app->viewport_->set_molecule(&app->mol);
        app->clear_selection();
        app->update_title();
        app->set_status("Placed fragment");
        return;
    }

    if (app->merge_pending && !sel.empty()) {
        if (!app->edits_allowed()) return;
        app->merge_pending = false;
        int target = sel.back();
        if (app->fragment.empty()) {
            app->set_warning("No fragment loaded");
        } else {
            app->push_undo();
            auto result = merge_fragment(app->mol, app->fragment,
                                         target, app->hot_atom, app->expendable_h);
            if (!result.ok) {
                app->set_warning(result.msg);
            } else {
                app->last_merge_start = result.new_bond_start;
                app->last_merge_end = result.new_bond_end;
                app->clear_selection();
                app->redraw();
                app->update_title();
                char buf[64];
                snprintf(buf, sizeof(buf), "Merged: %d new atoms",
                         result.new_bond_end - result.new_bond_start + 1);
                app->set_status(buf);
            }
        }
        return;
    }

    app->update_selection_info();
}

void App::window_cb(Fl_Widget*, void* data) {
    auto* app = static_cast<App*>(data);
    if (app->mol.modified) {
        int r = fl_choice("Unsaved changes. Quit anyway?", "Cancel", "Quit", nullptr);
        if (r == 0) return;
    }
    app->window_->hide();
}

void App::btn_cb(Fl_Widget* w, void* data) {
    auto* app = static_cast<App*>(data);
    std::string lbl = w->label() ? w->label() : "";
    auto& sel = app->viewport_->selection;

    if (lbl == "+H") {
        if (sel.empty()) { app->set_warning("Select atom(s) first"); return; }
        std::string cmd = ":ah";
        for (int i : sel) cmd += " " + std::to_string(i);
        app->execute_command(cmd);
    } else if (lbl == "-H") {
        if (sel.empty()) { app->set_warning("Select atom(s) first"); return; }
        std::string cmd = ":dh";
        for (int i : sel) cmd += " " + std::to_string(i);
        app->execute_command(cmd);
    } else if (lbl == "Del") {
        if (sel.empty()) { app->set_warning("Select atom(s) first"); return; }
        std::string cmd = ":del";
        for (int i : sel) cmd += " " + std::to_string(i);
        app->execute_command(cmd);
    } else if (lbl == "Inv") {
        if (sel.empty()) { app->set_warning("Select a stereocenter"); return; }
        app->execute_command(":inv " + std::to_string(sel[0]));
    } else if (lbl == "Bond") {
        if (sel.size() != 2) { app->set_warning("Select exactly 2 atoms"); return; }
        app->execute_command(":b " + std::to_string(sel[0]) + " " + std::to_string(sel[1]));
    } else if (lbl == "Edit") {
        if (sel.size() >= 2 && sel.size() <= 4) {
            app->set_status(app->format_geometry(sel) + "  |  +/- to nudge");
        } else {
            app->set_warning("Select 2-4 atoms for geometry edit");
        }
    }
}

}  // namespace xyzedit
