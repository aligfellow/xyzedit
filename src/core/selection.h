#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "core/math3d.h"
#include "core/molecule.h"

namespace xyzedit {

inline constexpr std::size_t kCompactSelectionMinRangeLen = 5;

// Return atom indices whose projected centers are inside the given screen-space rectangle.
std::vector<int> pick_atoms_in_screen_rect(const Molecule& mol,
                                           const Mat3& rotation,
                                           double zoom,
                                           double center_x,
                                           double center_y,
                                           double center_z,
                                           double screen_cx,
                                           double screen_cy,
                                           int x0,
                                           int y0,
                                           int x1,
                                           int y1);

// Build a compact selection label; preserves first-seen selection order, removes
// duplicates, and compresses ascending consecutive runs with length >= min_range_len
// into "start-end". Shorter runs stay as "SymIdx".
std::string format_selection_compact(const Molecule& mol,
                                     const std::vector<int>& selection,
                                     std::size_t min_range_len = kCompactSelectionMinRangeLen);

}  // namespace xyzedit
