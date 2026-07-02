#pragma once

#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Input.H>

#include <string>

#include "gui/mol_viewport.h"

namespace xyzedit {

class AppHost;  // forward declare

// Fragment tab: a SMILES entry, an element add/swap row, a compact fragment
// dropdown, and the fragment viewer. `:f` with no args draws the full fragment
// list over the viewer for keyboard users. Reads fragment/hot/expendable from AppHost.
class FragPanel : public Fl_Group {
public:
    FragPanel(int x, int y, int w, int h, const std::string& fragments_dir);

    void set_host(AppHost* host) { host_ = host; }
    void load_fragment_view();
    void refresh_view();
    void set_show_numbers(bool v) { frag_view_->view.show_numbers = v; frag_view_->redraw(); }
    void retheme();

    void draw() override;
    void resize(int x, int y, int w, int h) override;

private:
    AppHost* host_ = nullptr;
    std::string fragments_dir_;

    Fl_Input* smiles_ = nullptr;
    Fl_Choice* choice_ = nullptr;
    Fl_Input* elem_ = nullptr;
    Fl_Button* add_ = nullptr;
    Fl_Button* swap_ = nullptr;
    MolViewport* frag_view_ = nullptr;

    void populate_choice();
    void layout_children();
    static void smiles_cb(Fl_Widget*, void* data);
    static void choice_cb(Fl_Widget*, void* data);
    static void add_cb(Fl_Widget*, void* data);
    static void swap_cb(Fl_Widget*, void* data);
    static void frag_view_cb(Fl_Widget*, void* data);
};

}  // namespace xyzedit
