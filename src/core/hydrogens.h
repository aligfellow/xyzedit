#pragma once

#include <vector>

#include "core/molecule.h"

namespace xyzedit {

// Add hydrogens to specified atoms using pure geometry.
// Infers hybridization from existing bond angles and places H accordingly.
// If count > 0, adds exactly that many H per atom (ignores valence).
// If count == 0, adds up to max valence.
// Returns total number of H added.
int add_hydrogens_geom(Molecule& mol, const std::vector<int>& atom_indices, int count = 0);

// Reposition existing terminal H on specified atoms to ideal geometry.
// Does not add or remove — just moves existing H to fit the current coordination.
void redistribute_hydrogens(Molecule& mol, const std::vector<int>& atom_indices);

}  // namespace xyzedit
