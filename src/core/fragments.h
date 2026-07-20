#pragma once

#include <string>
#include <vector>

#include "core/molecule.h"

namespace xyzedit {

struct MergeResult {
    bool ok;
    std::string msg;
    int new_bond_start;  // index of first new atom in main mol (for partial opt)
    int new_bond_end;    // index of last new atom
};

struct AddResult {
    bool ok;
    std::string msg;
    int first_atom;
    int last_atom;
};

// Append a disconnected copy of fragment with its centroid at position.
AddResult add_fragment(Molecule& main, const Molecule& fragment, const Vec3& position);

// Merge fragment into main molecule by REPLACING target_idx.
// target_idx: atom in main molecule to replace (gets removed)
// hot_idx: atom in fragment that plugs into target's position
//
// The selected atom is removed. The hot atom takes its place,
// bonding to target's former neighbor(s). The full fragment
// (including hot) is appended.
//
// Algorithm:
//   1. Find target's parent (first neighbor in main mol)
//   2. Remove target from main mol
//   3. Position hot_atom at target's old position
//   4. Append entire fragment to main mol
//   5. Bond hot to parent (using target's former bond)
// expendable_h: specific H on hot_atom to remove (-1 = auto-pick closest)
MergeResult merge_fragment(Molecule& main, const Molecule& fragment,
                           int target_idx, int hot_idx, int expendable_h = -1);

// Load a fragment from an XYZ file in the data/fragments/ directory.
Molecule load_fragment(const std::string& name);

// List available fragment names from data/fragments/.
std::vector<std::string> list_fragments(const std::string& fragments_dir);

}  // namespace xyzedit
