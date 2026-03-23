#pragma once

#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Input.H>

#include <functional>
#include <string>
#include <vector>

#include "core/molecule.h"
#include "gui/mol_viewport.h"

namespace xyzedit {

class FragPanel : public Fl_Group {
public:
    FragPanel(int x, int y, int w, int h, const std::string& fragments_dir);

    // The currently loaded fragment
    Molecule fragment;
    int hot_atom = -1;       // atom that plugs into main mol
    int expendable_h = -1;   // which H on hot_atom gets removed (red outline)

    // Callbacks
    std::function<void()> on_merge;
    std::function<void()> on_fragment_loaded;
    std::function<void()> on_hot_atom_picked;
    std::function<void()> on_interaction;  // any fragment panel interaction - deselect main tool

    void set_fragments_dir(const std::string& dir);
    void auto_pick_expendable();
    std::vector<int>& frag_view_sel();
    void refresh_view();  // call after setting fragment externally  // access fragment viewer selection

private:
    Fl_Box* title_;
    MolViewport* frag_view_;
    Fl_Input* smiles_input_;
    Fl_Button* gen_btn_;
    Fl_Choice* lib_choice_;
    Fl_Button* load_btn_;
    Fl_Box* hot_label_;
    Fl_Button* merge_btn_;
    Fl_Box* status_;

    std::string fragments_dir_;
    std::vector<std::string> frag_names_;
    void load_from_smiles();
    void load_from_library();
    void update_fragment_view();
    void update_hot_label();

    static void gen_cb(Fl_Widget*, void* data);
    static void load_cb(Fl_Widget*, void* data);
    static void merge_cb(Fl_Widget*, void* data);
    static void frag_view_cb(Fl_Widget*, void* data);
};

}  // namespace xyzedit
