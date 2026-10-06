#pragma once

#include <optional>
#include <string>
#include <vector>

#include "core/commands.h"
#include "core/history.h"
#include "core/keymap.h"
#include "core/molecule.h"
#include "core/opt_state.h"
#include "core/view_state.h"

namespace xyzedit {

struct MergeResult;  // forward declare (defined in fragments.h)
struct AddResult;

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
    std::optional<int> hot_atom;
    std::optional<int> expendable_h;
    bool show_frag_list = false;

    std::vector<Molecule> frames;
    std::optional<int> frame_idx;
    int total_frames = 0;

    // Read mode (issue #58): read-only trajectory viewing. Multi-frame files
    // auto-enter; 'i' or :read exits. Chrome (sidebar) visibility is a separate
    // flag so any mode - or the user via :sb - can drive it.
    AppMode mode = AppMode::Edit;
    bool sidebar_visible = true;
    bool playing = false;
    double play_fps = 20.0;

    std::vector<std::string> input_files;
    int file_idx = -1;

    bool merge_pending = false;
    bool add_pending = false;    // armed add: click viewport to place a disconnected fragment
    bool swap_pending = false;   // armed swap: click atoms to change them to swap_element
    int swap_element = 0;        // target Z while swap_pending
    Molecule swap_preview() const;  // single bare atom of swap_element (empty if none)
    int unbonded_atom_ = -1;             // last atom cleared by :b i * (for toggle-rebond)
    std::vector<int> unbonded_neighbors_;
    std::optional<int> last_merge_start;
    std::optional<int> last_merge_end;

    // --- UI methods (override per frontend) ---
    virtual void set_status(const std::string& s) = 0;
    virtual void set_warning(const std::string& s) = 0;
    void redraw();  // updates rotation center, then calls do_redraw()
    virtual void update_title() = 0;
    virtual void set_selection(const std::vector<int>& sel) = 0;
    virtual std::vector<int> get_selection() = 0;
    virtual void clear_selection() = 0;
    virtual void quit() = 0;
    bool open_file(const std::string& path);  // false = read failed (warning shown)
    void save_file(const std::string& path);
    virtual bool confirm_overwrite_multiframe() { return false; }  // FLTK shows dialog
    virtual void start_optimization(bool all, XtbMethod method, int charge, int mult,
                                     const std::string& level, int threads) = 0;
    virtual ViewState& get_view() = 0;     // access frontend's view state
    virtual void viewport_size(int& w, int& h) const { w = 800; h = 600; }  // drawable area; headless default
    virtual void do_redraw() = 0;          // frontend-specific redraw
    virtual void on_fragment_loaded() {}   // new fragment data — reset viewport
    virtual void on_fragment_changed() {}  // hot atom changed — update selection display
    virtual void on_frame_changed() {}     // new file/molecule in the viewport — reset view
    virtual void on_selection_changed() {} // selection changed via a shared action — refresh info
    virtual void on_view_changed() {}      // view toggles changed — sync dependent widgets
    virtual void on_help() {}              // :help — surface the help (e.g. Help sidebar tab)
    virtual void on_chrome_changed() {}    // sidebar visibility changed — relayout
    virtual void on_play_changed() {}      // playback started/stopped/re-paced — arm/disarm clock
    virtual void on_mode_changed() {}      // read mode entered/exited — sync mode indicators

    // --- Layout constants (shared by both frontends) ---
    static constexpr int CMDBAR_H = 34;
    static constexpr double SIDEBAR_RATIO = 0.33;
    static constexpr double FRAG_HEIGHT_RATIO = 0.4;

    // --- Shared logic ---
    void execute_command(const std::string& cmd_str);
    // Perform a shared view/interaction action (from a key or button). Returns true
    // if handled. The single place these gestures are implemented for both frontends.
    bool dispatch_action(InputAction action);
    void push_undo();
    void do_undo();
    void do_redo();
    bool edits_allowed();
    void auto_pick_expendable_h();
    void auto_pick_expendable_heavy();
    void pick_frag_hot_atom(int clicked);  // handle click on fragment atom
    void cycle_expendable_h();             // cycle to next expendable H
    void cycle_expendable_any();           // cycle through all terminal neighbors
    void cycle_expendable_heavy();         // cycle through non-H terminal neighbors
    void handle_opt_tick();  // check preview + finish, update status

    // Format geometry info string for a selection (consistent everywhere)
    std::string format_geometry(const std::vector<int>& sel) const;

    // Geometry nudge: adjust distance/angle/torsion by +/- step. Returns true if applied.
    bool nudge_geometry(const std::vector<int>& sel, double sign);
    // Set a distance/angle/torsion to an absolute value (slider drag), coalescing
    // consecutive edits into a single undo via the same nudge_active_ path.
    bool set_geometry(const std::vector<int>& sel, double value);
    bool nudge_active_ = false;

    // Common post-merge bookkeeping: select new atoms, update state, return status message
    std::string finish_merge(const MergeResult& r);

    // --- Read mode / chrome / playback ---
    bool in_read_mode() const { return mode == AppMode::Read; }
    bool is_multiframe() const { return frame_idx && frames.size() > 1; }
    void enter_read_mode();   // snapshots + hides the sidebar; no-op if already in
    void exit_read_mode();    // stops playback, restores the sidebar snapshot
    void toggle_read_mode();
    void set_sidebar_visible(bool v);
    void toggle_play();       // Space: play/pause; at the last frame, replay from 1
    void stop_play();
    bool play_tick();         // one playback step from the frontend clock; false = stopped
    void play_speed(int dir); // +/-: step the fps ladder up/down
    double play_interval_s() const { return 1.0 / play_fps; }
    bool handle_shared_escape();        // Esc: cancel opt, else pause playback; true = consumed
    std::string title_text() const;     // window title incl. [frame/N] and [modified]
    const char* key_hint() const;       // 'h' status line for the current mode
    std::string read_hud_text() const;  // "37/240" / "> 10 fps  37/240" for the viewport HUD
    int read_hud_progress(int track_px) const;  // progress-bar px along track, -1 = no bar
    void frame_status();      // "Frame X/Y" + live geometry readout of the selection

    // Handle atom click in main viewport. Returns action taken.
    enum class ClickAction { NONE, PLACED, ADDED, MERGED, SELECTION_CHANGED };
    struct ClickResult {
        ClickAction action = ClickAction::NONE;
        std::string message;
    };
    ClickResult handle_atom_click(int picked_idx, int viewport_x = -1, int viewport_y = -1);

private:
    // Atom clipboard shared by hosts; survives file/frame changes.
    static Molecule clipboard_;
    void copy_selection();
    void paste_selection();

    // Per-command handlers (called from execute_command)
    void cmd_quit(const Command& cmd);
    void cmd_write(const Command& cmd);
    void cmd_edit(const Command& cmd);
    void cmd_dist(const Command& cmd);
    void cmd_angle(const Command& cmd);
    void cmd_torsion(const Command& cmd);
    void cmd_delete(const Command& cmd);
    void cmd_bond(const Command& cmd);
    void cmd_redetect(const Command& cmd);
    void cmd_add_atom(const Command& cmd);
    void cmd_add_h(const Command& cmd);
    void cmd_del_h(const Command& cmd);
    void cmd_change(const Command& cmd);
    void cmd_hot(const Command& cmd);
    void cmd_hot_del(const Command& cmd);
    void cmd_merge(const Command& cmd);
    void cmd_add_fragment(const Command& cmd);
    void cmd_smiles(const Command& cmd);
    void cmd_frag(const Command& cmd);
    void cmd_invert(const Command& cmd);
    void cmd_mirror(const Command& cmd);
    void cmd_select(const Command& cmd);
    void cmd_next(const Command& cmd);
    void cmd_prev(const Command& cmd);
    void cmd_jump(const Command& cmd);
    void cmd_opt(const Command& cmd);
    void cmd_play(const Command& cmd);

    void finish_add(const AddResult& result, bool was_empty, const Vec3& old_center);

    void goto_frame(int target);         // shared :n/:p/:j/playback body (target pre-clamped)
    void open_file_keep_camera(const std::string& path);  // :n/:p file crossing — camera held
    void frame_status(const std::vector<int>& sel);
    bool saved_sidebar_visible_ = true;  // chrome snapshot for read-mode enter/exit

    // Resolve atom targets: from command args (skipping first skip_args), or fall back to selection
    std::vector<int> resolve_targets(const Command& cmd, int skip_args = 0);
};

}  // namespace xyzedit
