#include "gui/app.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Menu_Bar.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_Tabs.H>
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
        fl_rectf(x(), y(), w(), h(), theme::fl_rgb(theme::BG_PANEL));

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

// Draggable divider between the main viewport and the sidebar. Draws a subtle
// grip line so the user can see it is draggable.
class Splitter : public Fl_Box {
public:
    App* app = nullptr;
    Splitter(int x, int y, int w, int h) : Fl_Box(x, y, w, h) {}
    int handle(int e) override {
        switch (e) {
            case FL_ENTER: fl_cursor(FL_CURSOR_WE); return 1;
            case FL_LEAVE: fl_cursor(FL_CURSOR_DEFAULT); return 1;
            case FL_PUSH:  return 1;
            case FL_DRAG:  if (app) app->set_sidebar_ratio_from_x(Fl::event_x()); return 1;
            default:       return Fl_Box::handle(e);
        }
    }
    void draw() override {
        fl_rectf(x(), y(), w(), h(), theme::fl_rgb(theme::BG_PANEL));
        fl_color(theme::fl_rgb(theme::BG_TOOLBAR));
        int cx = x() + w() / 2;
        fl_line(cx, y(), cx, y() + h());
    }
};

App::App(int argc, char** argv) {
    theme_name_ = "dark";
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "-l") == 0) theme_name_ = "light";
        else if (std::strcmp(argv[i], "-d") == 0) theme_name_ = "dark";
    }
    theme::apply(theme_name_);
    Fl::scheme("gtk+");            // minimal effect on our flat UI; mainly tabs/scrollbars
    Fl::visible_focus(0);          // no dotted focus rectangles on buttons

    auto* win = new AppWindow(900, 700, "xyzedit");
    win->app = this;
    window_.reset(win);
    window_->color(theme::fl_rgb(theme::BG_PANEL));
    window_->callback(window_cb, this);

    constexpr int MENU_H = 26;
    constexpr int SPLIT_W = 5;
    build_menu();  // menubar_ across the top (0,0,900,MENU_H)

    int vy = MENU_H;
    int vh = 700 - MENU_H - CMDBAR_H;
    int sw = static_cast<int>(900 * sidebar_ratio_);
    int vw = 900 - sw;         // splitter x = right edge of the viewport
    int sx = vw + SPLIT_W;     // sidebar content x
    int ssw = sw - SPLIT_W;    // sidebar content width
    viewport_ = new MolViewport(0, vy, vw, vh);
    viewport_->callback(viewport_cb, this);
    viewport_->set_host(this);  // route viewport key actions through the shared keymap

    auto* sp = new Splitter(vw, vy, SPLIT_W, vh);
    sp->app = this;
    splitter_ = sp;

    // Sidebar column: a tabbed panel (Fragment / Help) on top, and a persistent
    // edit-button strip along the bottom.
    constexpr int TOOLS_H = 28;
    constexpr int TABH = 24;  // Fl_Tabs label row height
    int tabs_h = vh - TOOLS_H;
    int body_y = vy + TABH;
    int body_h = tabs_h - TABH;
    int tools_y = vy + tabs_h;

    sidebar_tabs_ = new Fl_Tabs(sx, vy, ssw, tabs_h);
    sidebar_tabs_->box(FL_FLAT_BOX);
    sidebar_tabs_->color(theme::fl_rgb(theme::BG_TOOLBAR));          // tab-bar background
    sidebar_tabs_->selection_color(theme::fl_rgb(theme::BG_PANEL));  // active tab / body
    sidebar_tabs_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    sidebar_tabs_->labelsize(12);
    {
        // Fragment tab (the loaded fragment / fragment list).
        frag_panel_ = new FragPanel(sx, body_y, ssw, body_h, resolve_data_dir("data/fragments"));
        frag_panel_->label("Fragment");
        frag_panel_->set_host(this);

        // Help tab (the command/key cheat sheet).
        help_box_ = new HelpBox(sx, body_y, ssw, body_h);
        help_box_->label("Help");
    }
    sidebar_tabs_->end();
    sidebar_tabs_->value(frag_panel_);  // default to the Fragment tab

    // Persistent edit-button strip along the bottom of the sidebar. Rounded-flat
    // buttons (smooth via 1.4 AA, no gloss) that highlight on press.
    tools_ = new Fl_Group(sx, tools_y, ssw, TOOLS_H);
    tools_->box(FL_FLAT_BOX);
    tools_->color(theme::fl_rgb(theme::BG_PANEL));
    {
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
            b->box(FL_RFLAT_BOX);
            b->down_box(FL_RFLAT_BOX);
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
    layout_toolbar(sx, tools_y, ssw);

    cmdbar_ = new CommandBar(0, 700 - CMDBAR_H, 900, CMDBAR_H);
    cmdbar_->set_fragments_dir(resolve_data_dir("data/fragments"));
    cmdbar_->on_command = [this](const std::string& cmd) { execute_command(cmd); };

    window_->resizable(window_.get());
    window_->size_range(600, 400);
    window_->end();

    // Collect all file args (skip flags)
    for (int i = 1; i < argc; ++i) {
        if (argv[i][0] == '-') continue;
        input_files.emplace_back(argv[i]);
    }
    if (!input_files.empty()) {
        file_idx = 0;
        open_file(input_files[0]);
    } else {
        set_status("xyzedit - File > Open, or :e file / :help");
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
        frag_panel_->redraw();  // clear the merge banner
    }
}
void App::on_fragment_loaded() {
    frag_panel_->load_fragment_view();
    sidebar_tabs_->value(frag_panel_);  // surface the fragment when one is loaded
    sidebar_tabs_->redraw();
}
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
    constexpr int TOOLS_H = 28, TABH = 24, SPLIT_W = 5, MENU_H = 26;
    int sw = static_cast<int>(W * sidebar_ratio_);
    int vw = W - sw;
    int vy = MENU_H, vh = H - MENU_H - CMDBAR_H;
    int sx = vw + SPLIT_W, ssw = sw - SPLIT_W;

    int tabs_h = vh - TOOLS_H;
    int body_y = vy + TABH, body_h = tabs_h - TABH;
    int tools_y = vy + tabs_h;

    menubar_->resize(0, 0, W, MENU_H);
    viewport_->resize(0, vy, vw, vh);
    splitter_->resize(vw, vy, SPLIT_W, vh);
    sidebar_tabs_->resize(sx, vy, ssw, tabs_h);
    frag_panel_->resize(sx, body_y, ssw, body_h);
    help_box_->resize(sx, body_y, ssw, body_h);
    tools_->resize(sx, tools_y, ssw, TOOLS_H);
    layout_toolbar(sx, tools_y, ssw);
    cmdbar_->resize(0, H - CMDBAR_H, W, CMDBAR_H);
}

void App::set_sidebar_ratio_from_x(int mouse_x) {
    int W = window_->w();
    if (W <= 0) return;
    double r = static_cast<double>(W - mouse_x) / static_cast<double>(W);
    sidebar_ratio_ = std::clamp(r, 0.18, 0.6);
    relayout();
    window_->redraw();
}

// --- Menu bar -----------------------------------------------------------------

void App::build_menu() {
    menubar_ = new Fl_Menu_Bar(0, 0, 900, 26);
    menubar_->box(FL_FLAT_BOX);
    menubar_->color(theme::fl_rgb(theme::BG_TOOLBAR));
    menubar_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    menubar_->textsize(13);

    menubar_->add("File/Open...",    FL_COMMAND + 'o', menu_cb, this);
    menubar_->add("File/Save",       FL_COMMAND + 's', menu_cb, this);
    menubar_->add("File/Save As...", 0,                menu_cb, this, FL_MENU_DIVIDER);
    menubar_->add("File/Quit",       FL_COMMAND + 'q', menu_cb, this);

    menubar_->add("View/Dark theme",  0, menu_cb, this, FL_MENU_RADIO | (theme_name_ == "dark"  ? FL_MENU_VALUE : 0));
    menubar_->add("View/Light theme", 0, menu_cb, this, FL_MENU_RADIO | (theme_name_ == "light" ? FL_MENU_VALUE : 0));
    menubar_->add("View/Atom numbers", 0, menu_cb, this, FL_MENU_TOGGLE | FL_MENU_DIVIDER);
    menubar_->add("View/Bonds",        0, menu_cb, this, FL_MENU_TOGGLE | FL_MENU_VALUE);
    menubar_->add("View/Bond lengths", 0, menu_cb, this, FL_MENU_TOGGLE);

    menubar_->add("Help/Commands", 0, menu_cb, this);
    menubar_->add("Help/About",    0, menu_cb, this);
}

void App::menu_cb(Fl_Widget* w, void* data) {
    auto* app = static_cast<App*>(data);
    const Fl_Menu_Item* mi = static_cast<Fl_Menu_Bar*>(w)->mvalue();
    if (!mi || !mi->label()) return;
    std::string label = mi->label();
    if (label == "Open...")            app->menu_open();
    else if (label == "Save")          app->execute_command(":w");
    else if (label == "Save As...")    app->menu_save_as();
    else if (label == "Quit")          app->execute_command(":q");
    else if (label == "Dark theme")    app->set_theme("dark");
    else if (label == "Light theme")   app->set_theme("light");
    else if (label == "Atom numbers")  app->dispatch_action(InputAction::ToggleNumbers);
    else if (label == "Bonds")         app->dispatch_action(InputAction::ToggleBonds);
    else if (label == "Bond lengths")  app->dispatch_action(InputAction::ToggleLengths);
    else if (label == "Commands")    { app->sidebar_tabs_->value(app->help_box_); app->sidebar_tabs_->redraw(); }
    else if (label == "About")         fl_message("xyzedit - a lightweight, vim-style molecular XYZ editor.");
}

void App::menu_open() {
    Fl_Native_File_Chooser fc;
    fc.title("Open XYZ file");
    fc.type(Fl_Native_File_Chooser::BROWSE_FILE);
    fc.filter("XYZ files\t*.xyz");
    if (fc.show() == 0 && fc.filename() && fc.filename()[0])
        execute_command(std::string(":e ") + fc.filename());
}

void App::menu_save_as() {
    Fl_Native_File_Chooser fc;
    fc.title("Save XYZ as");
    fc.type(Fl_Native_File_Chooser::BROWSE_SAVE_FILE);
    fc.filter("XYZ files\t*.xyz");
    fc.options(Fl_Native_File_Chooser::SAVEAS_CONFIRM);
    if (fc.show() == 0 && fc.filename() && fc.filename()[0])
        execute_command(std::string(":w ") + fc.filename());
}

// --- Live theming -------------------------------------------------------------

void App::set_theme(const std::string& name) {
    theme_name_ = name;
    theme::apply(name);
    retheme();
}

void App::retheme() {
    // Widgets that cache their colours must be re-set; those that read the theme
    // globals at draw time (viewport, help, fragment overlays) just need a redraw.
    window_->color(theme::fl_rgb(theme::BG_PANEL));
    menubar_->color(theme::fl_rgb(theme::BG_TOOLBAR));
    menubar_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    sidebar_tabs_->color(theme::fl_rgb(theme::BG_TOOLBAR));
    sidebar_tabs_->selection_color(theme::fl_rgb(theme::BG_PANEL));
    sidebar_tabs_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    tools_->color(theme::fl_rgb(theme::BG_PANEL));
    for (auto* b : tool_buttons_) {
        b->color(theme::fl_rgb(theme::BG_TOOLBAR));
        b->selection_color(theme::fl_rgb(theme::SELECTION_COLOR));
        b->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    }
    frag_panel_->retheme();
    cmdbar_->retheme();
    window_->redraw();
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
