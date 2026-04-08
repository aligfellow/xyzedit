#pragma once
#ifdef HAS_RDKIT

#include <string>

#include "core/molecule.h"

namespace xyzedit {

// Convert SMILES string to a 3D Molecule using RDKit.
Molecule smiles_to_mol(const std::string& smiles);

// Convert current Molecule to canonical SMILES using RDKit DetermineBonds.
std::string mol_to_smiles(const Molecule& mol);

}  // namespace xyzedit

#endif  // HAS_RDKIT
