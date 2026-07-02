#include "gui/app.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/fl_ask.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iostream>

#include "core/constants.h"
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

        const auto& sections = help_model();
        for (size_t s = 0; s < sections.size(); ++s) {
            if (s > 0) hy += 3;
            if (hy + L.head_line_h + L.line_h > max_y) next_col();
            if (hy + L.head_line_h > max_y) continue;

            fl_font(FL_COURIER_BOLD, L.head_sz);
            fl_color(theme::fl_rgb(theme::TEXT_PRIMARY));
            fl_draw(sections[s].heading.c_str(), hx, hy);
            hy += L.head_line_h;

            fl_font(FL_COURIER, L.body_sz);
            fl_color(theme::fl_rgb(body_col));
            for (const auto& line : sections[s].lines) {
                if (hy + L.line_h > max_y) next_col();
                if (hy + L.line_h > max_y) break;
                fl_draw(line.c_str(), hx + 4, hy);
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
    int handle(int event) override {
        // Global key handling - works regardless of which widget has focus.
        // Let the command bar handle its own keys when it's active.
        if ((event == FL_KEYBOARD || event == FL_SHORTCUT) && app &&
            !app->is_command_active()) {
            int key = Fl::event_key();
            const char* text = Fl::event_text();
            bool ctrl = (Fl::event_state() & FL_CTRL) != 0;
            bool shift = (Fl::event_state() & FL_SHIFT) != 0;

            if (text && text[0] == ':') {
                if (app->consume_pending_at_repeat()) app->repeat_last_command();
                else app->activate_command();
                return 1;
            }
            if (ctrl && key == 'z') { app->do_undo(); return 1; }
            if (ctrl && key == 'y') { app->do_redo(); return 1; }
            if (key == FL_Escape) { app->clear_pending_at_repeat(); app->handle_escape(); return 1; }
            if (!ctrl && app->handle_app_key(key, text, shift)) return 1;
            // Any other unhandled key cancels a pending @-repeat.
            app->clear_pending_at_repeat();
        }
        return Fl_Double_Window::handle(event);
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
    viewport_->set_host(this);  // route viewport key actions through the shared keymap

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
        // Toolbar buttons as data: one row of equal-width columns spanning the sidebar.
        struct ToolButton { const char* label; const char* tip; };
        static const ToolButton TOOLBAR[] = {
            {"+H",   "Add hydrogen to selection (:ah)"},
            {"-H",   "Remove hydrogen from selection (:dh)"},
            {"Del",  "Delete selected atoms (:del)"},
            {"Inv",  "Invert stereocenter at first selected atom (:inv)"},
            {"Bond", "Toggle bond between 2 selected atoms (:b)"},
            {"Edit", "Set distance/angle/torsion of 2-4 selected atoms"},
        };
        for (const auto& tb : TOOLBAR) {
            auto* b = new Fl_Button(0, 0, 10, 10, tb.label);
            b->box(FL_ROUNDED_BOX);
            b->down_box(FL_ROUNDED_BOX);
            b->color(theme::fl_rgb(theme::BG_TOOLBAR));
            b->selection_color(theme::fl_rgb(theme::SELECTION_COLOR));
            b->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
            b->labelsize(11);
            b->tooltip(tb.tip);
            b->callback(btn_cb, this);
            tool_buttons_.push_back(b);
        }
    }
    tools_->end();
    layout_toolbar(vw, tools_y, sw);

    int help_y = tools_y + TOOLS_H;
    int help_h = vh - frag_h - TOOLS_H;
    help_box_ = new HelpBox(vw, help_y, sw, help_h);

    cmdbar_ = new CommandBar(0, 700 - CMDBAR_H, 900, CMDBAR_H);
    cmdbar_->set_fragments_dir(resolve_data_dir("data/fragments"));
    cmdbar_->on_command = [this](const std::string& cmd) { execute_command(cmd); };

    window_->resizable(window_.get());
    window_->size_range(600, 400);
    window_->end();

    // Collect all file args (skip flags)
    for (int i = 1; i < argc; ++i) {
        if (argv[i][0] != '-') input_files.emplace_back(argv[i]);
    }
    if (!input_files.empty()) {
        file_idx = 0;
        open_file(input_files[0]);
    } else {
        set_status("xyzedit - :e file to open, :help for commands");
    }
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
ViewState& App::get_view() { return viewport_->view; }
void App::do_redraw() { viewport_->redraw(); frag_panel_->redraw(); }  // keep the merge banner in sync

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

bool App::is_command_active() const { return cmdbar_->is_command_active(); }
void App::activate_command() { cmdbar_->activate_command(); }
bool App::consume_pending_at_repeat() {
    if (!pending_at_repeat_) return false;
    pending_at_repeat_ = false;
    return true;
}
void App::repeat_last_command() {
    std::string last = cmdbar_->last_command();
    if (last.empty()) { set_warning("No previous command"); return; }
    execute_command(last);
}
bool App::handle_app_key(int key, const char* text, bool /*shift*/) {
    // '@' arms a command-repeat; it is frontend-specific and checked first.
    if (text && text[0] == '@') {
        pending_at_repeat_ = true;
        set_status("@ - press : to repeat last command");
        return true;
    }
    pending_at_repeat_ = false;

    // Shared view/interaction keys via the keymap (works even during optimization,
    // matching the viewport keys; edit actions self-guard via edits_allowed()).
    KeyEvent ev = fltk_key_event(key, text, false);
    if (InputAction action = map_key(ev); action != InputAction::NoAction) {
        dispatch_action(action);
        return true;
    }

    // Frontend-specific keys below.
    if (opt.running) {
        set_warning("Optimization running - please wait");
        return true;
    }
    if (key == 'h') {
        set_status(": cmd | R/Shift+L box | L/M rotate | g/G grow/shrink | 1/2 zoom | wasd pan | n b l z");
        return true;
    }
    return false;
}

void App::handle_escape() {
    if (opt.running) {
        opt.cancel.store(true, std::memory_order_release);
        set_status("Cancelling optimization...");
    } else {
        clear_selection();
        update_selection_info();
        merge_pending = false;
        swap_pending = false;
        swap_element = 0;
        frag_panel_->redraw();  // clear the merge banner
    }
}
void App::on_fragment_loaded() { frag_panel_->load_fragment_view(); }
void App::on_fragment_changed() { frag_panel_->refresh_view(); }
void App::on_frame_changed() { viewport_->set_molecule(&mol); }
void App::on_selection_changed() { update_selection_info(); }
void App::on_view_changed() { frag_panel_->set_show_numbers(viewport_->view.show_numbers); }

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

void App::layout_toolbar(int x, int y, int w) {
    constexpr int TOOLS_H = 28;
    const int n = static_cast<int>(tool_buttons_.size());
    if (n == 0) return;
    const int margin = 4, gap = 2;
    int bw = std::max(1, (w - 2 * margin - (n - 1) * gap) / n);
    int bx = x + margin;
    for (int i = 0; i < n; ++i) {
        int right = (i == n - 1) ? (x + w - margin) : (bx + bw);  // last column fills the remainder
        tool_buttons_[i]->resize(bx, y + 3, right - bx, TOOLS_H - 6);
        bx = right + gap;
    }
}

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
    layout_toolbar(vw, tools_y, sw);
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

    int picked = sel.empty() ? -1 : sel.back();
    auto result = app->handle_atom_click(picked);

    switch (result.action) {
        case ClickAction::PLACED:
            app->viewport_->set_molecule(&app->mol);
            app->set_status(result.message);
            break;
        case ClickAction::MERGED:
            app->set_status(result.message);
            break;
        case ClickAction::SELECTION_CHANGED:
            app->update_selection_info();
            break;
        case ClickAction::NONE:
            break;
    }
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
        // Prefill the command bar with the geometry command for the current selection,
        // cursor ready for the value (e.g. ":a 1 2 3 "). Precise value entry through the
        // same command path; +/- keys still nudge interactively.
        if (sel.size() < 2 || sel.size() > 4) {
            app->set_warning("Select 2-4 atoms for geometry edit");
            return;
        }
        const char* verb = (sel.size() == 2) ? "d" : (sel.size() == 3) ? "a" : "t";
        std::string cmd = verb;
        for (int i : sel) cmd += " " + std::to_string(i);
        cmd += " ";  // ready for the value
        app->cmdbar_->activate_command_with(cmd);
    }
}

}  // namespace xyzedit
