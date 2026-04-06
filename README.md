# xyzedit

A lightweight, vim-style molecular editor for XYZ files. Fast, native, keyboard-driven. Works over SSH with X11 forwarding.

Two binaries:
- **`xyzedit`** — pure X11, lightweight (~275KB), vim-style, ideal for clusters and SSH
- **`xyzedit-gui`** — FLTK GUI with fragment panel and geometry sliders (optional)

## Quick start

```bash
# Clone and run (precompiled Linux x86_64 binary included)
git clone <repo> && cd xyzedit
./xyzedit molecule.xyz

# Or the full GUI version
./xyzedit-gui molecule.xyz
```

## Features

- Load, view, and edit XYZ molecular structure files
- Multi-frame XYZ trajectory support (`:n`/`:p` to navigate)
- Vim-style `:` command bar with history (Up/Down arrows)
- Distance, angle, and torsion editing with `+`/`-` nudge keys
- Bond detection using xyzgraph-style VDW thresholds with geometric cleanup
- Fragment library: merge pre-built XYZ or SMILES-generated fragments
- Geometric hydrogen placement for any coordination number (tetrahedral through octahedral+)
- Rough optimization via xTB (`:o` for GFN-FF, `:o gfn2` for GFN2-xTB, with charge/mult support)
- Stereocenter inversion (`:inv`)
- Element swap (`:swap`), atom addition (`:atom`), deletion (`:del`)
- Undo/redo (Ctrl+Z/Y), dark/light themes (`-d`/`-l`)
- Keyboard zoom (`/`/`\`) and mouse scroll zoom
- Font scaling (`[`/`]`), atom numbers (`n`), bond lengths (`l`)
- Print XYZ to stdout (`z`)

## Build

### With SMILES and optimiser support (recommended)

```bash
conda env create -f environment.yml
conda activate xyzedit-build
make clean && make
```

The conda env provides xTB, RDKit (C++ headers + libs) and Boost headers. Everything else uses system tools (g++, cmake, X11).

### Without conda (no SMILES)

```bash
make clean && make
```

Requires only a C++17 compiler, cmake, and X11 dev headers. Builds everything except `:smi` — element input and XYZ fragment loading still work.

### Build outputs

```
./xyzedit       — pure X11, keyboard-driven (default)
./xyzedit-gui   — FLTK GUI version (built automatically if FLTK is found)
```

FLTK is optional. On Arch: `pacman -S fltk`. On Ubuntu: `apt install libfltk1.3-dev`.

### xTB for geometry optimization

The `:o` command uses the [xTB](https://github.com/grimme-lab/xtb) binary for rough geometry optimization. Install via conda (included in `environment.yml`) or system package manager:

```bash
# Already in the conda build env, or:
conda install -c conda-forge xtb
```

xTB is detected at build time from the conda env and the path is compiled in. If not found at build time, it falls back to PATH lookup at runtime. 
- if using precompiled binary, ensure that xTB is available on PATH

## Usage

```
xyzedit [options] [file.xyz]
xyzedit-gui [options] [file.xyz]

Options:
  -h    Show help
  -d    Dark theme (default)
  -l    Light theme
```

## Keys

| Key | Action |
|-----|--------|
| `:` | Command mode |
| `Esc` | Clear selection / cancel |
| `wasd` | Pan |
| arrows | Rotate |
| left-drag | Box-select atoms (replace selection) |
| right/middle-drag | Rotate |
| `/` `\` | Zoom in/out |
| scroll | Zoom |
| `+` `-` | Nudge distance/angle/torsion |
| `[` `]` | Font size |
| `n` `b` `l` | Toggle numbers/bonds/lengths |
| `z` | Print XYZ to stdout |
| `g` `G` | Grow/shrink selection | 
| `h` | Show help |
| `Ctrl+Z/Y` | Undo/redo |

## Commands

| Command | Action |
|---------|--------|
| `:d i j [val]` | Distance (query or set) |
| `:a i j k [val]` | Angle |
| `:t i j k l [val]` | Torsion |
| `:b [i j]` | Toggle bond (uses selection if no args) |
| `:s i [i...]` | Toggle selection (`:s 1-5`, `:s 1,3,8`, `:s *`, `:s none`) |
| `:swap sym [i]` | Swap element in place (bonds unchanged) |
| `:ah [i...]` | Add hydrogen |
| `:dh [i...]` | Remove hydrogen |
| `:del [i...] \| *` | Delete atoms (`:del *` deletes all) |
| `:atom sym [i]` | Generate saturated atom as fragment, or merge at atom i |
| `:f name\|help\|clear` | Load/list/clear XYZ fragment |
| `:inv [i]` | Invert stereocenter |
| `:smi SMILES` | Load SMILES fragment |
| `:h [i]` | Set hot atom / cycle expendable H |
| `:m i` | Merge fragment at atom |
| `:o [all] [gfn2] [c=N] [m=N] [l=loose]` | Geometry optimization (see below) |
| `:err` | Show last full error message (GUI) |
| `:w [file]` | Save |
| `:e file` | Open |
| `:n` / `:p` | Next/prev frame |
| `:q` | Quit (`:q!` force, `:wq` save+quit) |

## Fragment workflow

1. Type SMILES (e.g. `c1ccccc1`) or element (`C`, `Mn`) in fragment input, press Enter
2. Click hot atom in fragment viewer (gold ring) — click again to cycle expendable H (red ring)
3. Click target atom in main viewport — fragment merges, expendable H removed

Pre-built fragments in `data/fragments/`: CH3, OH, NH2, phenyl, benzene, cyclohexane, COOH, CF3, CN, CHO, SH, PH3, NO2, vinyl, ethylene, acetyl, isopropyl.

## Geometry optimization (`:o`)

Runs [xTB](https://github.com/grimme-lab/xtb) geometry optimization using the FIRE engine. Requires xTB >= 6.6 (included in the conda build env).

**Syntax:** `:o [all] [gfn2|gfnff] [c=N] [m=N] [l=LEVEL]`

| Argument | Description | Default |
|----------|-------------|---------|
| `all` | Optimize all atoms (full optimization) | partial (selection only) |
| `gfn2` | Use GFN2-xTB method (slower, more accurate) | `gfnff` |
| `c=N` | Charge | 0 |
| `m=N` | Spin multiplicity | 1 |
| `l=LEVEL` | Convergence level | `loose` |

**Convergence levels:** `crude`, `sloppy`, `loose`, `lax`, `normal`, `tight`, `vtight`, `extreme` (xTB flags)

**Partial vs full optimization:**
- With atoms selected (`:s` or click): the selected atoms are optimized. All other atoms are constrained (`$constrain` with force constant 5.0), so neighboring atoms may still shift slightly. The status bar shows e.g. `GFN-FF (8/45 atoms)`.
- Without selection: full optimization of all atoms.
- After a fragment merge (`:m`), the new atoms are auto-selected — run `:o` to relax the join region.

**Examples:**
```
:o                   GFN-FF, loose, partial (selection)
:o all               GFN-FF, loose, full molecule
:o gfn2              GFN2-xTB, loose, partial
:o gfn2 l=tight      GFN2-xTB, tight convergence
:o all c=1 m=2       GFN-FF, charge +1, doublet, full
```

Press **Esc** to cancel a running optimization (geometry is restored).

## Data sources

- VDW radii: Charry & Tkatchenko, JCTC 2024, 20, 7469 (via xyzgraph)
- CPK colors: from xyzrender
- Bond detection: element-pair VDW thresholds with geometric cleanup (from xyzgraph)

## Architecture

```
src/core/    — shared logic (no UI dependency)
  app_host     — base class: model state + command execution
  opt_state    — async xTB optimization state machine
  molecule, elements, math3d, xyz_io, commands, history,
  fragments, hydrogens, render, colors, string_utils,
  smiles (optional RDKit), optimizer, paths

src/x11/     — pure X11 frontend (xyzedit, default)
  app (inherits AppHost), window, draw, main

src/gui/     — FLTK frontend (xyzedit-gui, optional)
  app (inherits AppHost), mol_viewport, frag_panel, command_bar, theme

tests/       — Catch2 unit tests (core only)
data/fragments/  — pre-built XYZ fragment files
```

## Contributors

- [James O'Brien (@JamesOBrien2)](https://github.com/JamesOBrien2) — optimisation integration.
