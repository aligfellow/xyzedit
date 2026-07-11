#pragma once

#include <cstdint>
#include <vector>

#include "core/math3d.h"
#include "core/molecule.h"

namespace xyzedit {

// A renderable atom ready for drawing (screen coords, color, size).
struct RenderAtom {
    int idx;
    double sx, sy, sz;        // screen x, y; z for depth sorting
    double radius;
    unsigned char r, g, b;    // fogged CPK color (flat / gradient mid-tone)
    int ring_type;            // 0=none, 1=gold selection, 2=red expendable
    std::string label;        // atom index label (empty if not showing)
    unsigned char lr, lg, lb; // label color
    int label_size;
    unsigned char hr, hg, hb; // gradient highlight (centre) - toward yellow
    unsigned char sr, sg, sb; // gradient shadow (edge) - toward blue
    int cel_stops;            // cel-shade bands: 2 for H, 3 for heavier atoms
};

// A renderable bond line.
struct RenderBond {
    double x1, y1, x2, y2;
    unsigned char r, g, b;
    double sz;                // z-depth for sorting
    int width;                // line width, px (from bond_width, zoom-scaled) — both frontends
};

// A draw command: either a bond or an atom, sorted by z-depth.
struct DrawCommand {
    enum Type : uint8_t { BOND, ATOM };
    Type type;
    int index;  // index into bonds or atoms vector
    double sz;  // z-depth for sorting
};

// A text label at a position.
struct RenderLabel {
    double sx, sy;
    std::string text;
    unsigned char r, g, b;
    int font_size;
};

struct RenderScene {
    std::vector<RenderAtom> atoms;
    std::vector<RenderBond> bonds;
    std::vector<RenderLabel> labels;       // atom numbers + bond lengths
    std::vector<DrawCommand> draw_order;   // Z-sorted back to front (bonds + atoms interleaved)
    double outline_px = 0.0;               // atom outline ring thickness, px (0 = none); both frontends
    double outline_unit_px = 0.0;          // the outline_width=1 equivalent (selection ring floor)
};

// Build a render scene from molecule state.
// This is backend-agnostic - both FLTK and X11 use the same output.
RenderScene build_scene(const Molecule& mol, const Mat3& rotation,
                        double zoom, double pan_x, double pan_y,
                        double center_x, double center_y, double center_z,
                        double view_cx, double view_cy,
                        const std::vector<int>& selection,
                        bool highlight_expendable,
                        bool show_numbers, bool show_symbols, bool show_bonds,
                        bool show_lengths, double font_scale,
                        uint32_t bg_color);

}  // namespace xyzedit
