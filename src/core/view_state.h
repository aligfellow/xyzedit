#pragma once

#include <vector>

#include "core/constants.h"
#include "core/math3d.h"
#include "core/molecule.h"

namespace xyzedit {

// Shared view state for molecule rendering. Both frontends (FLTK, X11)
// delegate to this instead of duplicating rotation/zoom/pan/pick logic.
struct ViewState {
    Mat3 rotation = Mat3::identity();
    double zoom = constants::kDefaultZoom;
    double pan_x = 0, pan_y = 0;
    double center_x = 0, center_y = 0, center_z = 0;

    bool show_numbers = false;
    bool show_symbols = false;
    bool show_bonds = true;
    bool show_lengths = false;
    double font_scale = 1.0;

    // Reset view to fit a molecule in a viewport of given pixel size.
    void reset(const Molecule& mol, int viewport_w, int viewport_h);

    // Recompute rotation center from current molecule without resetting rotation/zoom/pan.
    void update_center(const Molecule& mol);

    // Pick the frontmost atom at screen position (mx, my).
    // screen_cx/cy is the viewport center in screen coords.
    // Returns -1 if no atom hit.
    int pick_atom(const Molecule& mol, double screen_cx, double screen_cy,
                  int mx, int my) const;
};

}  // namespace xyzedit
