#!/usr/bin/env python3

from __future__ import annotations

import argparse
import os
import sys
from pathlib import Path


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser()
    parser.add_argument("--input", required=True)
    parser.add_argument("--output", required=True)
    parser.add_argument("--method", required=True)
    parser.add_argument("--charge", type=int, default=0)
    parser.add_argument("--multiplicity", type=int, default=1)
    parser.add_argument("--level", required=True)
    parser.add_argument("--fixed", default="")
    return parser.parse_args()


def read_xyz(path: str):
    lines = Path(path).read_text().splitlines()
    natoms = int(lines[0].strip())
    atoms = []
    for line in lines[2 : 2 + natoms]:
        symbol, x, y, z = line.split()[:4]
        atoms.append([symbol, float(x), float(y), float(z)])
    return atoms


def write_xyz(path: str, atoms, comment: str = "fake tblite output") -> None:
    with open(path, "w", encoding="utf-8") as handle:
        handle.write(f"{len(atoms)}\n")
        handle.write(comment + "\n")
        for symbol, x, y, z in atoms:
            handle.write(f"{symbol} {x:.10f} {y:.10f} {z:.10f}\n")


def emit_preview(atoms, step: int) -> None:
    print(len(atoms))
    print(f"iter: {step}")
    for symbol, x, y, z in atoms:
        print(f"{symbol} {x:.10f} {y:.10f} {z:.10f}")
    sys.stdout.flush()


def main() -> int:
    args = parse_args()
    mode = os.environ.get("XYZEDIT_FAKE_TBLITE_MODE", "success")

    if mode == "missing_dependency":
        print(
            "Missing Python dependency 'tblite'. Install ase and tblite-python in the active environment.",
            file=sys.stderr,
        )
        return 2

    if mode == "failure":
        print("Fake tblite driver failed during optimization", file=sys.stderr)
        return 9

    atoms = read_xyz(args.input)
    if atoms:
        atoms[0][1] += 0.25
        atoms[0][2] -= 0.10
        atoms[0][3] += 0.05

    emit_preview(atoms, 1)
    emit_preview(atoms, 2)
    write_xyz(args.output, atoms)

    capture = os.environ.get("XYZEDIT_FAKE_TBLITE_CAPTURE")
    if capture:
        Path(capture).write_text(
            "\n".join(
                [
                    f"method={args.method}",
                    f"charge={args.charge}",
                    f"multiplicity={args.multiplicity}",
                    f"level={args.level}",
                    f"fixed={args.fixed}",
                ]
            )
            + "\n",
            encoding="utf-8",
        )

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
