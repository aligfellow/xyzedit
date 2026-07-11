#pragma once

#include <FL/Fl_Widget.H>

#include <cstdint>
#include <vector>

#include "core/keymap.h"
#include "core/math3d.h"
#include "core/molecule.h"
#include "core/render.h"
#include "core/view_state.h"

namespace xyzedit {

class AppHost;  // forward declare — keyboard actions are dispatched through the host

// Translate an FLTK key event into the toolkit-neutral KeyEvent used by map_key.
KeyEvent fltk_key_event(int fl_key, const char* fl_text, bool ctrl);

class MolViewport : public Fl_Widget {
public:
    MolViewport(int x, int y, int w, int h);

    void set_molecule(Molecule* mol);
    void reset_view();
    Molecule* mol_ptr() const { return mol_; }

    // Host used to dispatch shared view/interaction actions from key events.
    void set_host(AppHost* h) { host_ = h; }

    // Selection
    std::vector<int> selection;
    void clear_selection();
    void toggle_select(int idx);
    bool is_selected(int idx) const;

    // View state (shared struct)
    ViewState view;
    bool show_empty_text = true;  // show "No molecule loaded" when empty

    // If true, second selected atom gets red ring instead of gold (fragment viewer)
    bool highlight_expendable = false;

protected:
    void draw() override;
    int handle(int event) override;

private:
    Molecule* mol_ = nullptr;
    AppHost* host_ = nullptr;
    bool remote_warned_ = false;  // one-shot "remote draw unavailable" notice

    // Mouse interaction state
    int drag_x_ = 0, drag_y_ = 0;
    bool dragging_ = false;

    // Atom picking
    int pick_atom(int mx, int my) const;
    std::vector<int> pick_atoms_in_rect(int x0, int y0, int x1, int y1) const;

    // Drag-box selection state
    int drag_button_ = 0;
    bool shift_drag_ = false;
    bool box_selecting_ = false;
    int box_start_x_ = 0, box_start_y_ = 0;
    int box_end_x_ = 0, box_end_y_ = 0;
};

}  // namespace xyzedit
