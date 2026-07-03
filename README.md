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
- Rough optimization via xTB (`:o` for GFN-FF, `:o gfn2` for GFN2-xTB, `:o gxtb` for g-xTB, with charge/mult support)
- Stereocenter inversion (`:inv`)
- Element swap (`:swap`), atom addition (`:atom`), deletion (`:del`)
- Undo/redo (Ctrl+Z/Y), dark/light themes (`-d`/`-l`)
- Keyboard zoom (`1`/`2`) and mouse scroll zoom
- Font scaling (`3`/`4`), atom size (`5`/`6`), atom numbers (`n`), bond lengths (`l`)
- Print XYZ to stdout (`z`)
- **Interactive GUI (`xyzedit-gui`):** menu-driven sidebar (File / View / Fragment / Optimise / Preferences / Help), each opening a panel; every button runs the same command as its keypress. Fragment merge/swap modes, a distance/angle/torsion slider (Edit), and method/level optimisation controls
- **Appearance preferences** (atom size, bond width/colour, outline, fog, spherical atom gradients, base16 dark/light theme) editable live and saved to `~/.config/xyzedit/config`

## Build

### With FLTK, SMILES and optimiser support from conda

```bash
conda env create -f environment.yml
conda activate xyzedit-build
make clean && make
```

The conda env provides xTB, RDKit (C++ headers + libs) and Boost headers. Everything else uses system tools (g++, cmake, X11).

The FLTK GUI (`xyzedit-gui`) requires **system FLTK ≥ 1.4** (for antialiased Cairo/Pango rendering); it is not taken from conda. On Arch: `pacman -S fltk`; on Debian/Ubuntu: `apt install libfltk1.4-dev`. Point cmake at it if needed with `-DFLTK_INCLUDE_DIR=/usr/include -DFLTK_LIB=/usr/lib/libfltk.so`.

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

### xTB for geometry optimization

The `:o` command uses the [xTB](https://github.com/grimme-lab/xtb) binary for rough geometry optimization. Install via conda (included in `environment.yml`) or system package manager:

```bash
# Already in the conda build env, or:
conda install -c conda-forge xtb
```

xTB is resolved from `PATH` at runtime (no path is compiled into the binary), so the
same build is portable — just ensure `xtb` is on `PATH`. See [Geometry optimization](#geometry-optimization-o)
for installing a g-xtb build that also enables the `gxtb` method.

### Portable tarball (Linux)

`cpack` builds a self-contained tarball that runs without conda — the RDKit/Boost/FLTK
runtime libraries are bundled next to the binary (found via `$ORIGIN/../lib`), and
`data/fragments` is installed under `share/xyzedit`:

```bash
cd build && cpack           # -> xyzedit-<version>-linux-x86_64.tar.gz
```

Layout: `bin/xyzedit[-gui]`, `lib/*.so` (bundled deps), `share/xyzedit/fragments/`.
Only the base desktop stack (glibc, X11, cairo/pango, OpenGL) is assumed present on the
target. `xtb` is still an external `PATH` dependency (install separately).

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
| `1` `2` | Zoom in/out |
| scroll | Zoom |
| `+` `-` | Nudge distance/angle/torsion |
| `3` `4` | Font size |
| `5` `6` | Atom size |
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
| `:bonds` | Re-detect all bonds from geometry (VDW thresholds) |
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
| `:o [all] [gfnff\|gfn2\|gxtb] [n=N] [c=N] [m=N] [l=loose]` | Geometry optimization (see below) |
| `:err` | Show last full error message (GUI) |
| `:w [file]` | Save |
| `:e file` | Open |
| `:n [N]` / `:p [N]` (or `:N`) | Next/prev frame (step N, default 1); falls through to next/previous file at a boundary |
| `:j N` | Jump to frame N (1-based, within the current file) |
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

Runs [xTB](https://github.com/grimme-lab/xtb) geometry optimization using the FIRE engine. xyzedit finds the `xtb` executable on your `PATH` at runtime.

**Installing xTB:** grab a prebuilt, statically-linked binary for your platform from the
[grimme-lab/g-xtb releases](https://github.com/grimme-lab/g-xtb/tree/main/binaries)
(Linux/macOS/Windows), extract it, and put its `bin` directory on your `PATH`. That build
doubles as both classic xTB (GFN-FF / GFN2) **and** g-xTB (`--gxtb`), so it unlocks every
method below. Any xTB >= 6.6 works for GFN-FF/GFN2; the `gxtb` method specifically needs a
g-xtb build.

**Syntax:** `:o [all] [gfnff|gfn2|gxtb] [n=N] [c=N] [m=N] [l=LEVEL]`

| Argument | Description | Default |
|----------|-------------|---------|
| `all` | Optimize all atoms (full optimization) | partial (selection only) |
| `gfn2` | Use GFN2-xTB method (slower, more accurate) | `gfnff` |
| `gxtb` | Use g-xTB method (needs a [g-xtb](https://github.com/grimme-lab/g-xtb) build of xtb) | `gfnff` |
| `n=N` | xTB OpenMP thread count (`OMP_NUM_THREADS`) | `4` (Preferences: Cores) |
| `c=N` | Charge | 0 |
| `m=N` | Spin multiplicity | 1 |
| `l=LEVEL` | Convergence level | `loose` |

The **Cores** value in the Optimise panel is persisted to the config file and reloaded on
next launch. xyzedit sets a fixed `OMP_STACKSIZE=4G` (and raises the stack `rlimit` on
Linux/macOS) before invoking xTB to avoid the classic large-molecule stack-overflow crash.
If `OMP_NUM_THREADS` matters to you, `n=N` (or the Cores box) is authoritative.

**Convergence levels:** `crude`, `sloppy`, `loose`, `lax`, `normal`, `tight`, `vtight`, `extreme` (xTB flags)

**Partial vs full optimization:**
- With atoms selected (`:s` or click): the selected atoms are optimized. All other atoms are constrained (`$constrain` with force constant 5.0), so neighboring atoms are essentially fixed but may still shift slightly. The status bar shows e.g. `GFN-FF (8/45 atoms)`.
- Without selection: full optimization of all atoms.
- After a fragment merge (`:m`), the new atoms are auto-selected — run `:o` to relax the join region.

**Examples:**
```
:o                   GFN-FF, loose, partial (selection)
:o all               GFN-FF, loose, full molecule
:o gfn2              GFN2-xTB, loose, partial
:o gfn2 l=tight      GFN2-xTB, tight convergence
:o gxtb              g-xTB, loose, partial
:o gfn2 n=8          GFN2-xTB on 8 threads
:o all c=1 m=2       GFN-FF, charge +1, doublet, full
```

Press **Esc** to cancel a running optimization (geometry is restored).

## Acknowledgements

- van der Waals Radii: Jorge Charry and Alexandre Tkatchenko, J. Chem. Theory Comput., 2024, 20, 7469–7478. [DOI](https://doi.org/10.1021/acs.jctc.4c00784). (*via* [**xyzgraph**](https://github.com/aligfellow/xyzgraph)) 
- Bond detection: element-pair VDW thresholds with geometric cleanup (from [**xyzgraph**](https://github.com/aligfellow/xyzgraph)) 

## Contributors

- [James O'Brien (@JamesOBrien2)](https://github.com/JamesOBrien2) — optimisation integration.

## Future work

- CI-built precompiled binaries against modern FLTK for Linux/macOS/Windows.