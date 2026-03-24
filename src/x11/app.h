#pragma once

#include <string>
#include <vector>

#include "core/history.h"
#include "core/math3d.h"
#include "core/molecule.h"
#include "x11/window.h"

namespace xyzedit {

class X11App {
public:
    X11App(int argc, char** argv);
    int run();

private:
    X11Window win_;
    Molecule mol_;
    Molecule fragment_;
    History history_;
    std::string filepath_;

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
    int hot_atom_ = -1;
    int expendable_h_ = -1;
    bool merge_pending_ = false;
    bool show_frag_list_ = false;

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

    // Multi-frame
    std::vector<Molecule> frames_;
    int frame_idx_ = -1;
    int total_frames_ = 0;

    // Mouse state
    int drag_x_ = 0, drag_y_ = 0;
    bool dragging_ = false;
    bool running_ = true;

    // Theme colors
    // Colors come from core/colors.h - shared with FLTK

    static constexpr int CMDBAR_H = 34;
    static constexpr double SIDEBAR_RATIO = 0.30;
    static constexpr double FRAG_HEIGHT_RATIO = 0.4;

    void redraw();
    void open_file(const std::string& path);
    void save_file(const std::string& path);
    void update_title();
    void reset_view();
    void set_status(const std::string& s);
    void set_warning(const std::string& s);
    void update_selection_info();
    void push_undo();
    void do_undo();
    void do_redo();
    int pick_atom(int mx, int my);
    int pick_frag_atom(int mx, int my);
    void execute_command(const std::string& cmd_str);

    bool in_frag_region(int mx, int my) const;
    void handle_key(XKeyEvent& ev);
    void handle_button(XButtonEvent& ev);
    void handle_release(XButtonEvent& ev);
    void handle_motion(XMotionEvent& ev);
};

}  // namespace xyzedit
