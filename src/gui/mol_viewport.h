#pragma once

#include <FL/Fl_Widget.H>

#include <cstdint>
#include <functional>
#include <vector>

#include "core/math3d.h"
#include "core/molecule.h"

namespace xyzedit {

class MolViewport : public Fl_Widget {
public:
    MolViewport(int x, int y, int w, int h);

    void set_molecule(Molecule* mol);
    void reset_view();

    // Selection
    std::vector<int> selection;
    void clear_selection();
    void toggle_select(int idx);
    bool is_selected(int idx) const;

    // Display toggles
    bool show_numbers = false;
    bool show_bonds = true;
    bool show_lengths = false;
    double font_scale = 1.0;  // user-adjustable font scaling

    // Key event forwarded to app
    std::function<void(int key)> on_key;

    // If true, second selected atom gets red ring instead of gold (fragment viewer)
    bool highlight_expendable = false;

protected:
    void draw() override;
    int handle(int event) override;

private:
    Molecule* mol_ = nullptr;
    Mat3 rotation_;
    Projection proj_;
    double zoom_ = 40.0;
    double pan_x_ = 0, pan_y_ = 0;
    double center_x_ = 0, center_y_ = 0, center_z_ = 0;  // pinned centroid

    // Mouse interaction state
    int drag_x_ = 0, drag_y_ = 0;
    bool dragging_ = false;

    // Atom picking
    int pick_atom(int mx, int my) const;
    std::vector<int> pick_atoms_in_rect(int x0, int y0, int x1, int y1) const;

    // Depth fog: blend color toward background based on Z depth
    void fog_color(uint32_t base_rgb, double z_norm, unsigned char& r, unsigned char& g,
                   unsigned char& b) const;

    // Drag-box selection state
    int drag_button_ = 0;
    bool shift_drag_ = false;
    bool box_selecting_ = false;
    int box_start_x_ = 0, box_start_y_ = 0;
    int box_end_x_ = 0, box_end_y_ = 0;
};

}  // namespace xyzedit
