#pragma once

#include <FL/Fl_Button.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Text_Buffer.H>
#include <FL/Fl_Text_Display.H>

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include "core/history.h"
#include "core/molecule.h"
#include "core/optimizer.h"
#include "gui/command_bar.h"
#include "gui/frag_panel.h"
#include "gui/geom_panel.h"
#include "gui/mol_viewport.h"

namespace xyzedit {

class App {
public:
    App(int argc, char** argv);
    ~App();
    int run();
    void relayout();  // called on window resize

private:
    std::unique_ptr<Fl_Double_Window> window_;
    MolViewport* viewport_ = nullptr;
    FragPanel* frag_panel_ = nullptr;
    Fl_Group* tools_ = nullptr;
    GeomPanel* geom_panel_ = nullptr;
    Fl_Box* help_box_ = nullptr;
    CommandBar* cmdbar_ = nullptr;
    Molecule mol_;
    History history_;
    std::string filepath_;
    std::vector<Molecule> frames_;  // multi-frame trajectory
    int frame_idx_ = -1;           // -1 = single file, >=0 = trajectory frame
    int total_frames_ = 0;
    bool merge_pending_ = false;
    bool nudge_active_ = false;    // true while +/- chain is in progress
    int last_merge_start_ = -1;    // range of most recently merged atoms
    int last_merge_end_ = -1;

    // Async xTB optimization state
    std::thread opt_thread_;
    std::mutex opt_mutex_;
    std::atomic<bool> opt_running_{false};
    std::atomic<bool> opt_result_ready_{false};
    OptimizeResult opt_result_;
    int opt_anim_frame_ = 0;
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
    std::unique_ptr<Fl_Double_Window> err_win_;
    Fl_Text_Display* err_display_ = nullptr;
    Fl_Text_Buffer* err_buffer_ = nullptr;
    Fl_Button* err_copy_btn_ = nullptr;
    Fl_Button* err_close_btn_ = nullptr;

    enum class Mode { NONE, DEL, BOND, ADD_H, DEL_H, ADD_ELEMENT, CHANGE_ELEMENT };
    Mode mode_ = Mode::NONE;
    int mode_element_ = 0;         // Z for ADD/CHANGE_ELEMENT mode
    Fl_Button* active_mode_btn_ = nullptr;  // currently pressed mode button
    void set_mode(Mode m, int Z = 0, Fl_Button* btn = nullptr);
    void handle_mode_click(int atom_idx);

    static constexpr int CMDBAR_H = 34;
    static constexpr double SIDEBAR_RATIO = 0.27;  // sidebar = 27% of window width

    void open_file(const std::string& path);
    void save_file(const std::string& path);
    void update_title();
    void update_selection_info();
    void execute_command(const std::string& cmd_str);
    bool edits_allowed();
    std::vector<int> current_partial_scope() const;
    void start_optimization(bool optimize_all, XtbMethod method, int charge, int mult,
                             const std::string& opt_level = "loose");
    void apply_optimization_preview_if_ready();
    void finish_optimization_if_ready();
    void ensure_error_window();
    void show_error_window(const std::string& text);
    static void opt_anim_cb(void* data);

    // Edit with undo: saves state before the edit
    void push_undo();
    void do_undo();
    void do_redo();

    static void viewport_cb(Fl_Widget* w, void* data);
    static void window_cb(Fl_Widget* w, void* data);
    static void btn_cb(Fl_Widget* w, void* data);  // for tool buttons on RHS
};

}  // namespace xyzedit
