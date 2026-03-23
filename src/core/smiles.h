#pragma once
#ifdef HAS_RDKIT

#include <string>

#include "core/molecule.h"

namespace xyzedit {

// Convert SMILES string to a 3D Molecule using RDKit.
Molecule smiles_to_mol(const std::string& smiles);

}  // namespace xyzedit

#endif  // HAS_RDKIT
