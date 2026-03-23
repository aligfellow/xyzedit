#pragma once

#include <string>
#include <vector>

#include "core/molecule.h"

namespace xyzedit {

// Read XYZ file into a Molecule. Detects bonds automatically.
// For multi-frame files, reads only the first frame.
Molecule read_xyz(const std::string& path);

// Read all frames from a multi-frame XYZ file.
std::vector<Molecule> read_xyz_trajectory(const std::string& path);

// Write Molecule to XYZ file (single frame).
void write_xyz(const Molecule& mol, const std::string& path);

// Count frames in an XYZ file without reading all coordinates.
int count_xyz_frames(const std::string& path);

}  // namespace xyzedit
