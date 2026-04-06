#pragma once

#include <chrono>
#include <string>
#include <vector>

#include "core/app_host.h"
#include "core/math3d.h"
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
    void redraw() override;
    void update_title() override;
    void set_selection(const std::vector<int>& sel) override;
    std::vector<int> get_selection() override;
    void clear_selection() override;
    void quit() override;
    void start_optimization(bool all, XtbMethod method, int charge, int mult,
                             const std::string& level) override;
    void on_frame_changed() override;

private:
    X11Window win_;

    // View state
    Mat3 rotation_;
    double zoom_ = 40.0;
    double pan_x_ = 0, pan_y_ = 0;
    double center_x_ = 0, center_y_ = 0, center_z_ = 0;
    bool show_numbers_ = false;
    bool show_bonds_ = true;
    bool show_lengths_ = false;
    double font_scale_ = 1.0;

    // Fragment view
    Mat3 frag_rotation_;
    double frag_zoom_ = 40.0;

    // Selection
    std::vector<int> selection_;
    bool nudge_active_ = false;

    // Command bar
    std::string cmd_buf_;
    int cmd_cursor_ = 0;
    bool cmd_active_ = false;
    std::string status_text_;
    std::string info_text_;
    bool is_warning_ = false;
    std::vector<std::string> cmd_history_;
    int hist_pos_ = -1;
    int tab_idx_ = -1;

    // Optimization animation
    std::chrono::steady_clock::time_point opt_anim_next_;

    // Mouse state
    int drag_x_ = 0, drag_y_ = 0;
    int drag_button_ = 0;
    bool shift_drag_ = false;
    bool dragging_ = false;
    bool box_selecting_ = false;
    int box_start_x_ = 0, box_start_y_ = 0;
    int box_end_x_ = 0, box_end_y_ = 0;
    bool running_ = true;


    void draw();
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
