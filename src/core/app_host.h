#pragma once

#include <string>
#include <vector>

#include "core/history.h"
#include "core/molecule.h"
#include "core/opt_state.h"

namespace xyzedit {

// Base class for both frontends. Owns all shared model state.
// Frontends inherit and override the virtual UI methods.
class AppHost {
public:
    virtual ~AppHost() = default;

    // --- Model state ---
    Molecule mol;
    History history;
    std::string filepath;
    OptState opt;

    Molecule fragment;
    int hot_atom = -1;
    int expendable_h = -1;
    bool show_frag_list = false;

    std::vector<Molecule> frames;
    int frame_idx = -1;
    int total_frames = 0;

    bool merge_pending = false;
    int last_merge_start = -1;
    int last_merge_end = -1;

    // --- UI methods (override per frontend) ---
    virtual void set_status(const std::string& s) = 0;
    virtual void set_warning(const std::string& s) = 0;
    virtual void redraw() = 0;
    virtual void update_title() = 0;
    virtual void set_selection(const std::vector<int>& sel) = 0;
    virtual std::vector<int> get_selection() = 0;
    virtual void clear_selection() = 0;
    virtual void quit() = 0;
    void open_file(const std::string& path);
    void save_file(const std::string& path);
    virtual bool confirm_overwrite_multiframe() { return false; }  // FLTK shows dialog
    virtual void start_optimization(bool all, XtbMethod method, int charge, int mult,
                                     const std::string& level) = 0;
    virtual void on_fragment_loaded() {}   // new fragment data — reset viewport
    virtual void on_fragment_changed() {}  // hot atom changed — update selection display
    virtual void on_frame_changed() {}     // frame navigation — reset view

    // --- Layout constants (shared by both frontends) ---
    static constexpr int CMDBAR_H = 34;
    static constexpr double SIDEBAR_RATIO = 0.33;
    static constexpr double FRAG_HEIGHT_RATIO = 0.4;

    // --- Shared logic ---
    void execute_command(const std::string& cmd_str);
    void push_undo();
    void do_undo();
    void do_redo();
    bool edits_allowed();
    void auto_pick_expendable_h();
    void pick_frag_hot_atom(int clicked);  // handle click on fragment atom
    void cycle_expendable_h();             // cycle to next expendable H
    void handle_opt_tick();  // check preview + finish, update status

    // Format geometry info string for a selection (consistent everywhere)
    std::string format_geometry(const std::vector<int>& sel) const;
};

}  // namespace xyzedit
