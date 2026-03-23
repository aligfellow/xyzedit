#!/usr/bin/env python3
"""Generate XYZ fragment files using RDKit headless 3D embedding."""

import os
import sys
from rdkit import Chem
from rdkit.Chem import AllChem

FRAGMENTS = {
    # --- Heteroaromatic rings (one per distinct geometry) ---
    "pyrrole":   "[nH]1cccc1",       # 5-mem 1N
    "imidaz":    "c1cnc[nH]1",       # 5-mem 2N
    "pyridine":  "c1ccncc1",         # 6-mem 1N
    "pyrim":     "c1cncnc1",         # 6-mem 2N

    # --- Fused ring systems ---
    "naph":      "c1ccc2ccccc2c1",   # naphthalene
    "indole":    "c1ccc2[nH]ccc2c1",
    "quin":      "c1ccc2ncccc2c1",   # quinoline

    # --- Saturated rings ---
    "cProp":     "C1CC1",            # cyclopropane
    "cPent":     "C1CCCC1",          # cyclopentane
    "cHex":      "C1CCCCC1",         # cyclohexane
    "piper":     "C1CCNCC1",         # piperidine
    "morph":     "C1COCCN1",         # morpholine

    # --- EDG (electron donating) ---
    "OMe":       "CO",               # methoxy
    "NMe2":      "CN(C)C",           # dimethylamino

    # --- EWG (electron withdrawing) ---
    "amide":     "C(=O)N",
    "ester":     "C(=O)OC",
    "SO2Me":     "CS(=O)(=O)C",      # sulfonyl

    # --- Common building blocks ---
    "Ph":        "c1ccccc1",         # phenyl
    "tBu":       "CC(C)(C)",         # tert-butyl
    "iPr":       "CC(C)C",           # isopropyl
    "allyl":     "CC=C",
    "proparg":   "CC#C",             # propargyl
    "vinyl":     "C=C",
    # Also kept from hand-crafted: CF3, CHO, CN, COOH, NO2, acetyl
}


def smiles_to_xyz(smiles, name):
    """Convert SMILES to 3D XYZ string via RDKit."""
    mol = Chem.MolFromSmiles(smiles)
    if mol is None:
        print(f"  SKIP {name}: invalid SMILES '{smiles}'", file=sys.stderr)
        return None

    mol = Chem.AddHs(mol)
    params = AllChem.ETKDGv3()
    params.randomSeed = 42
    status = AllChem.EmbedMolecule(mol, params)
    if status != 0:
        # Retry without constraints
        status = AllChem.EmbedMolecule(mol, randomSeed=42)
        if status != 0:
            print(f"  SKIP {name}: embedding failed", file=sys.stderr)
            return None

    AllChem.MMFFOptimizeMolecule(mol, maxIters=500)
    conf = mol.GetConformer()

    lines = [f"{mol.GetNumAtoms()}", name]
    for i in range(mol.GetNumAtoms()):
        atom = mol.GetAtomWithIdx(i)
        pos = conf.GetAtomPosition(i)
        sym = atom.GetSymbol()
        lines.append(f"{sym:2s}  {pos.x:12.6f}  {pos.y:12.6f}  {pos.z:12.6f}")

    return "\n".join(lines) + "\n"


def main():
    out_dir = os.path.join(os.path.dirname(__file__), "..", "data", "fragments")
    os.makedirs(out_dir, exist_ok=True)

    generated = []
    skipped = []

    for name, smiles in sorted(FRAGMENTS.items()):
        path = os.path.join(out_dir, f"{name}.xyz")
        if os.path.exists(path):
            print(f"  EXISTS {name}")
            continue

        xyz = smiles_to_xyz(smiles, name)
        if xyz is None:
            skipped.append(name)
            continue

        with open(path, "w") as f:
            f.write(xyz)
        generated.append(name)
        print(f"  OK {name}")

    print(f"\nGenerated: {len(generated)}, Skipped: {len(skipped)}")
    if skipped:
        print(f"Skipped: {', '.join(skipped)}")


if __name__ == "__main__":
    main()
