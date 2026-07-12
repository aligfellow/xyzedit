#pragma once

#include <chrono>
#include <string>
#include <vector>

#include "core/app_host.h"
#include "core/completion.h"
#include "core/math3d.h"
#include "core/view_state.h"
#include "x11/window.h"

namespace xyzedit {

class X11App : public AppHost {
public:
    X11App(int argc, char** argv);
    ~X11App();
    int run();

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
    void start_optimization(bool all, XtbMethod method, int charge, int mult,
                             const std::string& level, int threads) override;
    void on_frame_changed() override;
    void on_selection_changed() override { update_selection_info(); }
    // No on_chrome_changed override: every x11 chrome change ends in the trailing
    // draw() of its event handler (same deferral as the no-op do_redraw()).
    void on_play_changed() override;

private:
    X11Window win_;

    // View state
    ViewState view_;
    ViewState frag_view_;  // fragment viewport

    // Selection
    std::vector<int> selection_;

    // Command bar
    std::string cmd_buf_;
    int cmd_cursor_ = 0;
    bool cmd_active_ = false;
    std::string status_text_;
    std::string info_text_;
    bool is_warning_ = false;
    std::vector<std::string> cmd_history_;
    int hist_pos_ = -1;
    CmdCompleter completer_;

    // Optimization animation
    std::chrono::steady_clock::time_point opt_anim_next_;

    // Playback clock (deadline checked in the run() loop)
    std::chrono::steady_clock::time_point play_next_;

    // Mouse state
    int drag_x_ = 0, drag_y_ = 0;
    int drag_button_ = 0;
    bool shift_drag_ = false;
    bool dragging_ = false;
    bool box_selecting_ = false;
    int box_start_x_ = 0, box_start_y_ = 0;
    int box_end_x_ = 0, box_end_y_ = 0;
    bool running_ = true;
    bool start_read_ = false;         // -v: open in read mode
    long long appearance_mtime_ = 0;  // theme/element file stamp for live reload


    void draw();
    void draw_viewport(int vw, int vh);  // scene + box overlay + HUD into the buffer
    void redraw_viewport();  // drag hot path: repaint/copy only the molecule view
    void redraw_cmdbar();    // typing hot path: repaint/copy only the command bar
    int sidebar_w() const;  // 0 while the sidebar is hidden (read mode / :sb)
    void draw_box_selection(int vw, int vh);
    void draw_sidebar_backgrounds(int vw, int sw, int fh, int vh);
    void draw_fragment_panel(int vw, int sw, int fh);
    void draw_help_panel(int vw, int sw, int fh, int vh);
    void draw_command_bar();
    void reset_view();
    void update_selection_info();
    std::vector<int> current_partial_scope() const;
    bool tick_optimization();
    int pick_atom(int mx, int my);
    std::vector<int> pick_atoms_in_rect(int x0, int y0, int x1, int y1) const;
    int pick_frag_atom(int mx, int my);

    bool in_frag_region(int mx, int my) const;
    void handle_key(XKeyEvent& ev);
    void handle_button(XButtonEvent& ev);
    void handle_release(XButtonEvent& ev);
    void handle_motion(XMotionEvent& ev);
};

}  // namespace xyzedit
