#pragma once

#include <FL/Fl_Button.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Group.H>

#include <memory>
#include <string>

#include "core/history.h"
#include "core/molecule.h"
#include "gui/command_bar.h"
#include "gui/frag_panel.h"
#include "gui/geom_panel.h"
#include "gui/mol_viewport.h"

namespace xyzedit {

class App {
public:
    App(int argc, char** argv);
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

    enum class Mode { NONE, DEL, BOND, ADD_H, DEL_H, ADD_ELEMENT, CHANGE_ELEMENT };
    Mode mode_ = Mode::NONE;
    int mode_element_ = 0;         // Z for ADD/CHANGE_ELEMENT mode
    Fl_Button* active_mode_btn_ = nullptr;  // currently pressed mode button
    void set_mode(Mode m, int Z = 0, Fl_Button* btn = nullptr);
    void handle_mode_click(int atom_idx);

    static constexpr int CMDBAR_H = 26;
    static constexpr double SIDEBAR_RATIO = 0.27;  // sidebar = 27% of window width

    void open_file(const std::string& path);
    void save_file(const std::string& path);
    void update_title();
    void update_selection_info();
    void execute_command(const std::string& cmd_str);

    // Edit with undo: saves state before the edit
    void push_undo();
    void do_undo();
    void do_redo();

    static void viewport_cb(Fl_Widget* w, void* data);
    static void window_cb(Fl_Widget* w, void* data);
    static void btn_cb(Fl_Widget* w, void* data);  // for tool buttons on RHS
};

}  // namespace xyzedit
