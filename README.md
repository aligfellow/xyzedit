# xyzedit

A lightweight, vim-style molecular editor for XYZ files. Fast, native, keyboard-driven. Works over SSH with X11 forwarding.

Two binaries:
- **`xyzedit`** — pure X11, lightweight (~275KB), vim-style, ideal for clusters and SSH
- **`xyzedit-gui`** — FLTK based GUI, same general design, more cross-compatible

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
- Multi-frame XYZ trajectory support (`:n`/`:p` or `:N` to navigate; rolls over into the next/previous file when at a boundary)
- Multi-file XYZ support (`:n`/`:p` or `:N` to navigate)
- Vim-style `:` command bar with history (Up/Down arrows, `@:` to repeat last command)
- Distance, angle, and torsion editing with `+`/`-` nudge keys
- Bond detection using xyzgraph-style VDW thresholds with geometric cleanup
- Fragment library: merge pre-built XYZ or SMILES-generated fragments
- Geometric hydrogen placement for any coordination number (tetrahedral through octahedral+)
- Rough optimization via `tblite` (`:o` for default GFN1-xTB, `:o gfn2` for GFN2-xTB, with charge/mult support)
- Stereocenter inversion (`:inv`)
- Element swap (`:swap`), atom addition (`:atom`), deletion (`:del`)
- Undo/redo (Ctrl+Z/Y), dark/light themes (`-d`/`-l`)
- Keyboard zoom (`/`/`\`) and mouse scroll zoom
- Font scaling (`[`/`]`), atom numbers (`n`), bond lengths (`l`)
- Print XYZ to stdout (`z`)

## Build

### With FLTK, SMILES and optimiser support from conda

```bash
conda env create -f environment.yml
conda activate xyzedit-build
make clean && make
```

The conda env provides Python, ASE, `tblite` (Python API), RDKit (C++ headers + libs) and Boost headers. Everything else uses system tools (g++, cmake, X11).

### Without conda (no SMILES and FLTK may break)

```bash
make clean && make
```

Requires only a C++17 compiler, cmake, and X11 dev headers. Builds everything except `:smi` — element input and XYZ fragment loading still work.

### Build outputs

```
./xyzedit       — pure X11, keyboard-driven (default)
./xyzedit-gui   — FLTK GUI version (built automatically if FLTK is found)
```

### `tblite` for geometry optimization

The `:o` command uses the [tblite](https://tblite.readthedocs.io/en/latest/) Python package through a bundled helper script and ASE's FIRE optimizer. Install via conda (included in `environment.yml`) or add the Python dependencies manually:

```bash
# Already in the conda build env, or:
conda install -c conda-forge python ase tblite-python
```

At runtime `xyzedit` looks for `python3`/`python`, then runs the bundled `scripts/tblite_opt.py` driver. If you're using a precompiled binary, make sure the active Python environment can import both `ase` and `tblite`.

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
| `:f name\|path\|help\|clear` | Load fragment from library name or XYZ file path |
| `:inv [i]` | Invert stereocenter |
| `:smi SMILES` | Load SMILES fragment |
| `:smi` | Output current molecule as SMILES to stdout (requires RDKit) |
| `:h [i]` | Set hot atom / cycle expendable H |
| `:hh [i]` | Set hot atom / cycle expendable heavy (non-H) terminal atom |
| `:m i` | Merge fragment at atom |
| `:o [all] [gfn2] [c=N] [m=N] [l=loose]` | Geometry optimization (see below) |
| `:err` | Show last full error message (GUI) |
| `:w [file]` | Save |
| `:e file` | Open |
| `:n` / `:p` (or `:N`) | Next/prev frame; falls through to next/previous file at a boundary |
| `@:` | Repeat last command |
| `:q` | Quit (`:q!` force, `:wq` save+quit) |

## Fragment workflow

1. Type SMILES (*e.g.* `:smi c1ccccc1`), element (`:atom Mn`), or load an XYZ fragment (`:f` lists available fragments) or from file (`:f /path/to/file.xyz`)
2. Click atom (or `:h idx`) in fragment viewer to select as hot atom (gold ring) — click again (or `:h`) to cycle expendable H (red ring)
3. For non-H terminal removal (*e.g.* Br, Cl leaving groups), click again to cycle the expendable atom (red ring) or use `:hh` to cycle heavy expendable, or `:hh idx` for direct hot atom selection with heavy atom as expendable.
4. Click target atom in main viewport — fragment merges, expendable atom removed, new atoms highlighted
5. Optionally pre-optimise merged selection with `:o` (see below)

Pre-built fragments in `data/fragments/`: CH3, OH, NH2, phenyl, benzene, cyclohexane, COOH, CF3, CN, CHO, SH, PH3, NO2, vinyl, ethylene, acetyl, isopropyl.

## Geometry optimization (`:o`)

Runs [tblite](https://tblite.readthedocs.io/en/latest/) geometry optimization through ASE's FIRE engine. The default `:o` path uses GFN1-xTB, and `:o gfn2` switches to GFN2-xTB.

**Syntax:** `:o [all] [gfn2] [c=N] [m=N] [l=LEVEL]`

| Argument | Description | Default |
|----------|-------------|---------|
| `all` | Optimize all atoms (full optimization) | partial (selection only) |
| `gfn2` | Use GFN2-xTB method (slower, more accurate) | GFN1-xTB |
| `c=N` | Charge | 0 |
| `m=N` | Spin multiplicity | 1 |
| `l=LEVEL` | Convergence level | `loose` |

**Convergence levels:** `crude`, `sloppy`, `loose`, `lax`, `normal`, `tight`, `vtight`, `extreme` (mapped onto FIRE force thresholds and step limits in the bundled `tblite` driver)

**Partial vs full optimization:**
- With atoms selected (`:s` or click): the selected atoms are optimized. All other atoms are frozen via ASE constraints, so neighboring atoms remain fixed. The status bar shows e.g. `GFN1-xTB (8/45 atoms)`.
- Without selection: full optimization of all atoms.
- After a fragment merge (`:m`), the new atoms are auto-selected — run `:o` to relax the join region.

**Examples:**
```
:o                   GFN1-xTB, loose, partial (selection)
:o all               GFN1-xTB, loose, full molecule
:o gfn2              GFN2-xTB, loose, partial
:o gfn2 l=tight      GFN2-xTB, tight convergence
:o all c=1 m=2       GFN1-xTB, charge +1, doublet, full
```

Press **Esc** to cancel a running optimization (geometry is restored).

## Acknowledgements

- van der Waals Radii: Jorge Charry and Alexandre Tkatchenko, J. Chem. Theory Comput., 2024, 20, 7469–7478. [DOI](https://doi.org/10.1021/acs.jctc.4c00784). (*via* [**xyzgraph**](https://github.com/aligfellow/xyzgraph)) 
- Bond detection: element-pair VDW thresholds with geometric cleanup (from [**xyzgraph**](https://github.com/aligfellow/xyzgraph)) 

## Contributors

- [James O'Brien (@JamesOBrien2)](https://github.com/JamesOBrien2) — optimisation integration.

## Future work

- Replace `position()` with `insert_position()` in `command_bar.cpp` once FLTK >=1.4.0 is available on conda-forge.
