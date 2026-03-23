#pragma once

#include <cstdint>
#include <vector>

#include "core/math3d.h"
#include "core/molecule.h"

namespace xyzedit {

// A renderable atom ready for drawing (screen coords, color, size).
struct RenderAtom {
    int idx;
    double sx, sy;
    double radius;
    unsigned char r, g, b;    // fogged CPK color
    int ring_type;            // 0=none, 1=gold selection, 2=red expendable
    std::string label;        // atom index label (empty if not showing)
    unsigned char lr, lg, lb; // label color
    int label_size;
};

// A renderable bond line.
struct RenderBond {
    double x1, y1, x2, y2;
    unsigned char r, g, b;
};

// A text label at a position.
struct RenderLabel {
    double sx, sy;
    std::string text;
    unsigned char r, g, b;
    int font_size;
};

struct RenderScene {
    std::vector<RenderAtom> atoms;   // Z-sorted back to front
    std::vector<RenderBond> bonds;
    std::vector<RenderLabel> labels; // atom numbers + bond lengths
};

// Build a render scene from molecule state.
// This is backend-agnostic — both FLTK and X11 use the same output.
RenderScene build_scene(const Molecule& mol, const Mat3& rotation,
                        double zoom, double pan_x, double pan_y,
                        double center_x, double center_y, double center_z,
                        double view_cx, double view_cy,
                        const std::vector<int>& selection,
                        bool highlight_expendable,
                        bool show_numbers, bool show_bonds,
                        bool show_lengths, double font_scale,
                        uint32_t bg_color);

}  // namespace xyzedit
