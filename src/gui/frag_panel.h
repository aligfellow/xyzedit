#pragma once

#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Input.H>

#include <string>

#include "gui/mol_viewport.h"

namespace xyzedit {

class AppHost;

// Fragment tab: the fragment viewer on top, then a picker dropdown, a single
// SMILES/element entry, and Add/Merge/Swap mode buttons. Loading a fragment (dropdown
// or SMILES) enters Merge mode; Swap mode swaps a clicked main atom's element to
// the fragment's. `:f` with no args draws the full fragment list over the viewer.
class FragPanel : public Fl_Group {
public:
    FragPanel(int x, int y, int w, int h, const std::string& fragments_dir);

    void set_host(AppHost* host) { host_ = host; }
    void load_fragment_view();
    void refresh_view();
    void mode_changed();   // re-sync viewer + mode buttons after a merge/swap toggle or Esc
    void set_show_numbers(bool v) { frag_view_->view.show_numbers = v; frag_view_->redraw(); }
    void retheme();

    void draw() override;
    void resize(int x, int y, int w, int h) override;

private:
    AppHost* host_ = nullptr;
    std::string fragments_dir_;

    MolViewport* frag_view_ = nullptr;
    Fl_Choice* choice_ = nullptr;
    Fl_Input* smiles_ = nullptr;
    Fl_Button* add_btn_ = nullptr;
    Fl_Button* merge_btn_ = nullptr;
    Fl_Button* swap_btn_ = nullptr;

    Molecule single_atom_;   // hot element shown alone in Swap mode

    void populate_choice();
    void layout_children();
    void update_mode_buttons();
    void sync_viewer(bool force = false);  // refit only when the shown molecule changes (or force)
    void mark_selection();   // update highlighted atoms without refitting the view
    static void smiles_cb(Fl_Widget*, void* data);
    static void choice_cb(Fl_Widget*, void* data);
    static void add_cb(Fl_Widget*, void* data);
    static void merge_cb(Fl_Widget*, void* data);
    static void swap_cb(Fl_Widget*, void* data);
    static void frag_view_cb(Fl_Widget*, void* data);
};

}  // namespace xyzedit
