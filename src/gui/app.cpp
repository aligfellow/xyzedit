#include "gui/app.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Input_.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/fl_ask.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iostream>

#include "core/colors.h"
#include "core/constants.h"
#include "core/elements.h"
#include "core/paths.h"
#include "core/selection.h"
#include "core/settings.h"
#include "gui/theme.h"

namespace xyzedit {

// Map a sidebar panel title to its menu-bar item index (menu order: File, View,
// Fragment, Optimise, Preferences, Help, About). The Files panel's title is "Files"
// but the menu label is "File".
static int menu_index_for_panel(const std::string& title) {
    if (title == "Files")       return 0;
    if (title == "View")        return 1;
    if (title == "Fragment")    return 2;
    if (title == "Optimise")    return 3;
    if (title == "Preferences") return 4;
    if (title == "Help")        return 5;
    if (title == "About")       return 6;
    return -1;
}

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
            bool ctrl = (Fl::event_state() & (FL_CTRL | FL_META)) != 0;
            bool shift = (Fl::event_state() & FL_SHIFT) != 0;

            if (ctrl && (key == 'c' || key == 'v')) {
                if (dynamic_cast<Fl_Input_*>(Fl::focus()))
                    return Fl_Double_Window::handle(event);
                app->dispatch_action(map_key(fltk_key_event(key, text, true), app->mode));
                return 1;
            }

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
    load_settings();               // ~/.config/xyzedit/config (atom size, theme, ...)
    colors::load_custom_themes();  // ~/.config/xyzedit/themes/*.theme
    load_element_overrides();      // ~/.config/xyzedit/elements
    theme_name_ = settings().theme;
    bool start_read = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "-l") == 0) theme_name_ = "light";
        else if (std::strcmp(argv[i], "-d") == 0) theme_name_ = "dark";
        else if (std::strcmp(argv[i], "-v") == 0) start_read = true;
    }
    settings().theme = theme_name_;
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
    constexpr int MODESW_W = 110;
    build_menu();  // menubar_ across the top, minus the mode switch (top-right)
    menubar_->resize(0, 0, 900 - MODESW_W, MENU_H);
    modeswitch_ = new ModeSwitch(900 - MODESW_W, 0, MODESW_W, MENU_H, this);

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

    // Sidebar: single menu-driven panel + edit-button strip, self-contained.
    sidebar_ = new Sidebar(sx, vy, ssw, vh, this, resolve_data_dir("data/fragments"),
                           [this] { viewport_->redraw(); },                  // live pref change
                           [this](const std::string& t) { set_theme(t); },   // theme switch
                           [this] { menu_open(); },
                           [this] { execute_command(":w"); },
                           [this] { menu_save_as(); },
                           [this] { execute_command(":q"); });

    // Mark the active menu item whenever the sidebar panel changes (incl. the
    // initial Fragment panel shown during Sidebar construction).
    sidebar_->set_on_panel_change([this](const std::string& title) {
        menubar_->set_active(menu_index_for_panel(title));
    });
    menubar_->set_active(menu_index_for_panel(sidebar_->current_panel_title()));

    cmdbar_ = new CommandBar(0, 700 - CMDBAR_H, 900, CMDBAR_H);
    cmdbar_->set_fragments_dir(resolve_data_dir("data/fragments"));
    cmdbar_->on_command = [this](const std::string& cmd) { execute_command(cmd); };

    window_->resizable(window_.get());
    window_->size_range(600, 400);
    window_->end();

    // Live-reload appearance: poll the theme/element files ~1s and re-apply on edit.
    appearance_mtime_ = colors::appearance_mtime();
    Fl::add_timeout(1.0, watch_appearance_cb, this);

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
    // -v, or several files to flip through, start read-only (multi-frame files
    // already auto-enter via open_file). Startup-only: crossing files later must
    // not drag a user who pressed 'i' back into read mode.
    if (start_read || input_files.size() > 1) enter_read_mode();
}

App::~App() {
    Fl::remove_timeout(opt_anim_cb, this);
    Fl::remove_timeout(play_cb, this);
}

int App::run() {
    window_->show();
    return Fl::run();
}

// --- AppHost virtual overrides ---

void App::set_status(const std::string& s) { cmdbar_->set_status(s); }
void App::set_warning(const std::string& s) { cmdbar_->set_warning(s); }
ViewState& App::get_view() { return viewport_->view; }
void App::viewport_size(int& w, int& h) const { w = viewport_->w(); h = viewport_->h(); }
void App::do_redraw() { viewport_->redraw(); sidebar_->frag_panel()->redraw(); }  // keep the merge banner in sync

void App::update_title() { window_->copy_label(title_text().c_str()); }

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
    if (InputAction action = map_key(ev, mode); action != InputAction::NoAction) {
        dispatch_action(action);
        return true;
    }

    // Frontend-specific keys below.
    if (opt.running) {
        set_warning("Optimization running - please wait");
        return true;
    }
    if (key == 'h') {
        set_status(key_hint());
        return true;
    }
    return false;
}

void App::handle_escape() {
    if (handle_shared_escape()) return;  // opt cancel / playback pause; never exits the mode
    clear_selection();
    update_selection_info();
    merge_pending = false;
    add_pending = false;
    swap_pending = false;
    swap_element = 0;
    sidebar_->frag_panel()->mode_changed();  // clear banner + un-highlight mode buttons
}
void App::on_fragment_loaded() {
    sidebar_->frag_panel()->load_fragment_view();
    set_sidebar_visible(true);  // a hidden sidebar would swallow the fragment view
    sidebar_->show_fragment();  // surface the fragment when one is loaded
}
void App::on_fragment_changed() { sidebar_->frag_panel()->refresh_view(); }
void App::on_frame_changed() {
    viewport_->set_molecule(&mol);  // new file: reset camera + selection
    update_selection_info();        // drop the stale selection readout with it
}
void App::on_selection_changed() {
    update_selection_info();
    sidebar_->refresh_geometry_editor(viewport_->selection);
}
void App::on_view_changed() { sidebar_->set_show_numbers(viewport_->view.show_numbers); }
void App::on_help() {
    set_sidebar_visible(true);  // :help with hidden chrome must still show something
    sidebar_->show_help();
}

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
                              const std::string& opt_level, int threads) {
    handle_opt_tick();  // finalize any pending result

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
        snprintf(buf, sizeof(buf), "%s (%d atoms, q=%d, m=%d)",
                 method_name, mol.size(), charge, mult);
    else
        snprintf(buf, sizeof(buf), "%s (%d/%d atoms, q=%d, m=%d)", method_name,
                 static_cast<int>(opts.active_atoms.size()), mol.size(), charge, mult);
    opt.status_prefix = buf;
    set_status(opt.status_prefix + " starting...");

    opt.start(mol, std::move(opts), []() { Fl::awake(); });
    Fl::remove_timeout(opt_anim_cb, this);
    Fl::add_timeout(0.05, opt_anim_cb, this);
}

// --- Layout ---

void App::relayout() {
    int W = window_->w(), H = window_->h();
    constexpr int SPLIT_W = 5, MENU_H = 26, MODESW_W = 110;
    int sw = sidebar_visible ? static_cast<int>(W * sidebar_ratio_) : 0;
    int vw = W - sw;
    int vy = MENU_H, vh = H - MENU_H - CMDBAR_H;
    int sx = vw + SPLIT_W, ssw = sw - SPLIT_W;

    menubar_->resize(0, 0, W - MODESW_W, MENU_H);
    modeswitch_->resize(W - MODESW_W, 0, MODESW_W, MENU_H);
    viewport_->resize(0, vy, vw, vh);
    if (sidebar_visible) {
        splitter_->resize(vw, vy, SPLIT_W, vh);
        sidebar_->resize(sx, vy, ssw, vh);   // Sidebar lays out its own children
    }
    cmdbar_->resize(0, H - CMDBAR_H, W, CMDBAR_H);
}

void App::on_chrome_changed() {
    // sidebar_ratio_ is untouched, so the user's chosen split survives hide/show.
    if (sidebar_visible) { sidebar_->show(); splitter_->show(); }
    else { sidebar_->hide(); splitter_->hide(); }
    menubar_->set_active(sidebar_visible
        ? menu_index_for_panel(sidebar_->current_panel_title()) : -1);
    relayout();
    window_->redraw();
}

void App::play_cb(void* data) {
    auto* app = static_cast<App*>(data);
    if (app->play_tick()) Fl::repeat_timeout(app->play_interval_s(), play_cb, data);
}

void App::on_play_changed() {
    Fl::remove_timeout(play_cb, this);
    if (playing) Fl::add_timeout(play_interval_s(), play_cb, this);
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

void App::watch_appearance_cb(void* self) {
    auto* app = static_cast<App*>(self);
    long long m = colors::appearance_mtime();
    if (m != app->appearance_mtime_) {
        app->appearance_mtime_ = m;
        colors::load_custom_themes();
        load_element_overrides();
        colors::apply(settings().theme);  // pick up edits to the active theme
        app->retheme();
        app->viewport_->redraw();
    }
    Fl::repeat_timeout(1.0, watch_appearance_cb, self);
}

void App::build_menu() {
    menubar_ = new PanelMenuBar(0, 0, 900, 26);
    menubar_->box(FL_FLAT_BOX);
    menubar_->color(theme::fl_rgb(theme::BG_TOOLBAR));
    menubar_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    menubar_->textsize(13);

    // Bare top-level items: each opens its panel in the sidebar (all interaction
    // flows through the sidebar). Quit and About are the two direct actions.
    menubar_->add("File",        FL_COMMAND + 'o', menu_cb, this);
    menubar_->add("View",        0,                menu_cb, this);
    menubar_->add("Fragment",    0,                menu_cb, this);
    menubar_->add("Optimise",    0,                menu_cb, this);
    menubar_->add("Preferences", 0,                menu_cb, this);
    menubar_->add("Help",        0,                menu_cb, this);
    menubar_->add("About",       0,                menu_cb, this);
}

void App::on_mode_changed() { modeswitch_->redraw(); }

void App::menu_cb(Fl_Widget* w, void* data) {
    auto* app = static_cast<App*>(data);
    const Fl_Menu_Item* mi = static_cast<Fl_Menu_Bar*>(w)->mvalue();
    if (!mi || !mi->label()) return;
    std::string label = mi->label();

    // Menu items toggle the sidebar: a click reveals its panel, a re-click on the
    // active item hides the sidebar again (works in any mode, incl. read mode).
    std::string want_title = (label == "File") ? "Files" : label;
    if (app->sidebar_visible && app->sidebar_->current_panel_title() == want_title) {
        app->set_sidebar_visible(false);
        return;
    }
    app->set_sidebar_visible(true);

    if (label == "File")              app->sidebar_->show_files();
    else if (label == "View")         app->sidebar_->show_view();
    else if (label == "Fragment")     app->sidebar_->show_fragment();
    else if (label == "Optimise")     app->sidebar_->show_optimise();
    else if (label == "Preferences")  app->sidebar_->show_prefs();
    else if (label == "Help")         app->sidebar_->show_help();
    else if (label == "About")        app->sidebar_->show_about();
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
    settings().theme = name;
    theme::apply(name);
    retheme();
    save_settings();  // deliberate choice from the menu -> persist
}

void App::retheme() {
    // Widgets that cache their colours must be re-set; those that read the theme
    // globals at draw time (viewport, help, fragment overlays) just need a redraw.
    window_->color(theme::fl_rgb(theme::BG_PANEL));
    menubar_->color(theme::fl_rgb(theme::BG_TOOLBAR));
    menubar_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    sidebar_->retheme();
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
    auto result = app->handle_atom_click(picked,
                                         Fl::event_x() - app->viewport_->x(),
                                         Fl::event_y() - app->viewport_->y());

    switch (result.action) {
        case ClickAction::PLACED:
            app->viewport_->set_molecule(&app->mol);
            app->set_status(result.message);
            break;
        case ClickAction::ADDED:
            app->set_status(result.message);
            break;
        case ClickAction::MERGED:
            app->set_status(result.message);
            break;
        case ClickAction::SELECTION_CHANGED:
            app->on_selection_changed();  // also refreshes the geometry editor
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


}  // namespace xyzedit
