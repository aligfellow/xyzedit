#include "core/smiles.h"

#ifdef HAS_RDKIT

#include <stdexcept>
#include <vector>

#include <GraphMol/DetermineBonds/DetermineBonds.h>
#include <GraphMol/DistGeomHelpers/Embedder.h>
#include <GraphMol/ForceFieldHelpers/UFF/UFF.h>
#include <GraphMol/GraphMol.h>
#include <GraphMol/MolOps.h>
#include <GraphMol/SmilesParse/SmilesParse.h>
#include <GraphMol/SmilesParse/SmilesWrite.h>

#include "core/elements.h"

namespace xyzedit {

Molecule smiles_to_mol(const std::string& smiles) {
    std::unique_ptr<RDKit::RWMol> rwmol(RDKit::SmilesToMol(smiles));
    if (!rwmol) {
        throw std::runtime_error("Invalid SMILES: " + smiles);
    }

    RDKit::MolOps::addHs(*rwmol);

    // Generate multiple conformers, pick lowest energy.
    // Gives much better geometry for rings (chair cyclohexane, etc.)
    RDKit::DGeomHelpers::EmbedParameters params = RDKit::DGeomHelpers::srETKDGv3;
    params.randomSeed = 42;
    params.numThreads = 1;

    int num_confs = (rwmol->getNumAtoms() > 5) ? 50 : 10;
    auto conf_ids = RDKit::DGeomHelpers::EmbedMultipleConfs(*rwmol, num_confs, params);

    if (conf_ids.empty()) {
        // Fallback: single conformer with relaxed params
        params.useRandomCoords = true;
        int cid = RDKit::DGeomHelpers::EmbedMolecule(*rwmol, params);
        if (cid < 0)
            throw std::runtime_error("Failed to generate 3D coordinates for: " + smiles);
        conf_ids.push_back(cid);
    }

    // UFF optimize all conformers, pick lowest energy
    int best_conf = conf_ids[0];
    double best_energy = 1e30;

    for (int cid : conf_ids) {
        try {
            auto ff = std::unique_ptr<ForceFields::ForceField>(
                RDKit::UFF::constructForceField(*rwmol, 100, cid));
            if (ff) {
                ff->initialize();
                ff->minimize(500);
                double energy = ff->calcEnergy();
                if (energy < best_energy) {
                    best_energy = energy;
                    best_conf = cid;
                }
            }
        } catch (...) {
            // Skip failed conformers
        }
    }

    // Convert best conformer to our Molecule
    Molecule mol;
    const RDKit::Conformer& conf = rwmol->getConformer(best_conf);
    for (unsigned int i = 0; i < rwmol->getNumAtoms(); ++i) {
        int Z = rwmol->getAtomWithIdx(i)->getAtomicNum();
        auto pos = conf.getAtomPos(i);
        mol.add_atom(Z, pos.x, pos.y, pos.z);
    }

    for (const auto* bond : rwmol->bonds()) {
        mol.add_bond(bond->getBeginAtomIdx(), bond->getEndAtomIdx());
    }

    return mol;
}

std::string mol_to_smiles(const Molecule& mol) {
    if (mol.empty()) throw std::runtime_error("No molecule loaded");

    RDKit::RWMol rwmol;
    auto* conf = new RDKit::Conformer(mol.size());

    for (int i = 0; i < mol.size(); ++i) {
        RDKit::Atom atom(mol.atoms[i].Z);
        rwmol.addAtom(&atom);
        conf->setAtomPos(i, RDGeom::Point3D(
            mol.atoms[i].x, mol.atoms[i].y, mol.atoms[i].z));
    }
    rwmol.addConformer(conf, true);

    try {
        RDKit::determineBonds(rwmol);
    } catch (const std::exception&) {
        throw std::runtime_error(
            "Cannot determine bonds - check valence, metal centers, or unusual connectivity");
    }

    try {
        RDKit::MolOps::removeHs(rwmol);
        RDKit::MolOps::sanitizeMol(rwmol);
        RDKit::MolOps::removeStereochemistry(rwmol);
    } catch (const std::exception&) {
        throw std::runtime_error(
            "Cannot sanitize molecule - unusual bonding or valence");
    }

    return RDKit::MolToSmiles(rwmol);
}

}  // namespace xyzedit

#endif  // HAS_RDKIT
