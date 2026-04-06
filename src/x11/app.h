#pragma once

#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "core/history.h"
#include "core/math3d.h"
#include "core/molecule.h"
#include "core/optimizer.h"
#include "x11/window.h"

namespace xyzedit {

class X11App {
public:
    X11App(int argc, char** argv);
    ~X11App();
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
    int last_merge_start_ = -1;
    int last_merge_end_ = -1;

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

    // Async optimization
    std::thread opt_thread_;
    std::mutex opt_mutex_;
    std::atomic<bool> opt_running_{false};
    std::atomic<bool> opt_result_ready_{false};
    OptimizeResult opt_result_;
    int opt_anim_frame_ = 0;
    std::chrono::steady_clock::time_point opt_anim_next_;
    std::atomic<bool> opt_cancel_{false};
    std::string opt_status_prefix_;  // e.g. "GFN-FF (12/45 atoms)"
    Molecule opt_base_mol_;
    bool opt_live_applied_ = false;
    int opt_last_preview_iter_ = -1;
    std::mutex opt_preview_mutex_;
    bool opt_preview_ready_ = false;
    Molecule opt_preview_mol_;
    int opt_preview_iter_ = -1;
    std::string last_error_detail_;

    // Mouse state
    int drag_x_ = 0, drag_y_ = 0;
    int drag_button_ = 0;
    bool shift_drag_ = false;
    bool dragging_ = false;
    bool box_selecting_ = false;
    int box_start_x_ = 0, box_start_y_ = 0;
    int box_end_x_ = 0, box_end_y_ = 0;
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
    bool edits_allowed();
    std::vector<int> current_partial_scope() const;
    void start_optimization(bool optimize_all, XtbMethod method, int charge, int mult,
                             const std::string& opt_level = "loose");
    bool apply_optimization_preview_if_ready();
    bool finish_optimization_if_ready();
    bool tick_optimization();
    int pick_atom(int mx, int my);
    std::vector<int> pick_atoms_in_rect(int x0, int y0, int x1, int y1) const;
    int pick_frag_atom(int mx, int my);
    void execute_command(const std::string& cmd_str);

    bool in_frag_region(int mx, int my) const;
    void handle_key(XKeyEvent& ev);
    void handle_button(XButtonEvent& ev);
    void handle_release(XButtonEvent& ev);
    void handle_motion(XMotionEvent& ev);
};

}  // namespace xyzedit
