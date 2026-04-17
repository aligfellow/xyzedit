#!/usr/bin/env python3

from __future__ import annotations

import argparse
import sys
from pathlib import Path


LEVEL_SETTINGS = {
    "crude": (1.00, 80),
    "sloppy": (0.70, 120),
    "loose": (0.45, 180),
    "lax": (0.35, 220),
    "normal": (0.20, 300),
    "tight": (0.10, 420),
    "vtight": (0.05, 520),
    "extreme": (0.02, 700),
}


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Run xyzedit geometry optimization with tblite.")
    parser.add_argument("--input", required=True)
    parser.add_argument("--output", required=True)
    parser.add_argument("--method", required=True, choices=["gfn1", "gfn2"])
    parser.add_argument("--charge", type=int, default=0)
    parser.add_argument("--multiplicity", type=int, default=1)
    parser.add_argument("--level", default="loose", choices=sorted(LEVEL_SETTINGS))
    parser.add_argument("--fixed", default="")
    return parser.parse_args()


def load_modules():
    try:
        from ase.constraints import FixAtoms
        from ase.io import read, write
        from ase.optimize.fire import FIRE
    except ModuleNotFoundError as exc:
        print(
            f"Missing Python dependency '{exc.name}'. Install ase and tblite-python in the active environment.",
            file=sys.stderr,
        )
        raise SystemExit(2) from exc

    try:
        from tblite.ase import TBLite
    except ModuleNotFoundError as exc:
        print(
            f"Missing Python dependency '{exc.name}'. Install ase and tblite-python in the active environment.",
            file=sys.stderr,
        )
        raise SystemExit(2) from exc

    return FixAtoms, read, write, FIRE, TBLite


def parse_fixed_indices(text: str) -> list[int]:
    if not text.strip():
        return []
    out: list[int] = []
    for part in text.split(","):
        part = part.strip()
        if not part:
            continue
        out.append(int(part))
    return out


def emit_preview(atoms, step: int) -> None:
    sys.stdout.write(f"{len(atoms)}\n")
    sys.stdout.write(f"iter: {step}\n")
    for symbol, (x, y, z) in zip(atoms.get_chemical_symbols(), atoms.positions):
        sys.stdout.write(f"{symbol} {x:.10f} {y:.10f} {z:.10f}\n")
    sys.stdout.flush()


def main() -> int:
    args = parse_args()
    FixAtoms, read, write, FIRE, TBLite = load_modules()

    atoms = read(args.input)
    fixed = parse_fixed_indices(args.fixed)
    if fixed:
        atoms.set_constraint(FixAtoms(indices=fixed))

    method_name = {"gfn1": "GFN1-xTB", "gfn2": "GFN2-xTB"}[args.method]
    atoms.calc = TBLite(
        method=method_name,
        charge=args.charge,
        multiplicity=args.multiplicity,
    )

    fmax, max_steps = LEVEL_SETTINGS[args.level]
    optimizer = FIRE(atoms, logfile=sys.stdout)
    step = {"count": 0}

    def preview_hook() -> None:
        step["count"] += 1
        emit_preview(atoms, step["count"])

    optimizer.attach(preview_hook, interval=1)
    converged = optimizer.run(fmax=fmax, steps=max_steps)
    write(Path(args.output), atoms, format="xyz")

    if not converged:
        print(
            f"Optimization did not converge within {max_steps} FIRE steps at level '{args.level}'.",
            file=sys.stderr,
        )
        return 3

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
