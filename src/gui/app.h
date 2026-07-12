#pragma once

#include <FL/Fl_Double_Window.H>

#include <memory>
#include <string>
#include <vector>

#include "core/app_host.h"
#include "gui/command_bar.h"
#include "gui/mode_switch.h"
#include "gui/mol_viewport.h"
#include "gui/panel_menu_bar.h"
#include "gui/sidebar.h"

namespace xyzedit {

class App : public AppHost {
public:
    App(int argc, char** argv);
    ~App();
    int run();
    void relayout();

    // AppHost UI overrides
    void set_status(const std::string& s) override;
    void set_warning(const std::string& s) override;
    ViewState& get_view() override;
    void viewport_size(int& w, int& h) const override;
    void do_redraw() override;
    void update_title() override;
    void set_selection(const std::vector<int>& sel) override;
    std::vector<int> get_selection() override;
    void clear_selection() override;
    void quit() override;
    bool confirm_overwrite_multiframe() override;
    void start_optimization(bool all, XtbMethod method, int charge, int mult,
                             const std::string& level, int threads) override;
    void on_fragment_loaded() override;
    void on_fragment_changed() override;
    void on_frame_changed() override;
    void on_selection_changed() override;
    void on_view_changed() override;
    void on_help() override;
    void on_chrome_changed() override;
    void on_play_changed() override;
    void on_mode_changed() override;

    // Window-level key handling
    bool is_command_active() const;
    void activate_command();
    void handle_escape();
    bool handle_app_key(int key, const char* text, bool shift);

    // Vim-style "@:" — press @, then : replays the last command.
    bool consume_pending_at_repeat();
    void clear_pending_at_repeat() { pending_at_repeat_ = false; }
    void repeat_last_command();

private:
    std::unique_ptr<Fl_Double_Window> window_;
    PanelMenuBar* menubar_ = nullptr;
    ModeSwitch* modeswitch_ = nullptr;  // Edit|Read segments, top-right
    MolViewport* viewport_ = nullptr;
    Sidebar* sidebar_ = nullptr;
    Fl_Widget* splitter_ = nullptr;     // draggable viewport|sidebar divider
    CommandBar* cmdbar_ = nullptr;
    double sidebar_ratio_ = SIDEBAR_RATIO;  // sidebar fraction of the window width
    std::string theme_name_ = "dark";

    bool pending_at_repeat_ = false;

    long long appearance_mtime_ = 0;      // theme/element file stamp for live reload
    static void watch_appearance_cb(void* self);

public:
    void set_sidebar_ratio_from_x(int mouse_x);  // called by the splitter while dragging
private:
    void build_menu();
    void set_theme(const std::string& name);     // live theme switch
    void retheme();                              // re-apply theme colours to widgets
    void menu_open();
    void menu_save_as();
    static void menu_cb(Fl_Widget* w, void* data);
    void update_selection_info();
    std::vector<int> current_partial_scope() const;
    static void opt_anim_cb(void* data);
    static void play_cb(void* data);

    static void viewport_cb(Fl_Widget* w, void* data);
    static void window_cb(Fl_Widget* w, void* data);
};

}  // namespace xyzedit
