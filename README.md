# xyzedit

[![CI](https://img.shields.io/github/actions/workflow/status/aligfellow/xyzedit/ci.yml?branch=main&logo=github&label=CI)](https://github.com/aligfellow/xyzedit/actions/workflows/ci.yml)
[![License](https://img.shields.io/github/license/aligfellow/xyzedit)](https://github.com/aligfellow/xyzedit/blob/main/LICENSE)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-blue.svg)](https://en.cppreference.com/w/cpp/20)
[![Built with pixi](https://img.shields.io/badge/built%20with-pixi-e5b31b?logo=condaforge&logoColor=white)](https://pixi.sh)

A lightweight, vim-style molecular editor for XYZ files. Fast, native, keyboard-driven. Works over SSH with X11 forwarding.

Two binaries:
- **`xyzedit`** — the FLTK GUI, the primary cross-platform frontend (Linux/macOS/Windows)
- **`xyzedit-x11`** — pure X11, lightweight, vim-style, Linux-only, ideal for clusters and SSH

## Install

### Prebuilt binary (Linux x86_64)

Each release ships a self-contained tarball ([Releases](https://github.com/aligfellow/xyzedit/releases)) that runs on current desktop Linux with no toolchain — RDKit/Boost are bundled and FLTK is baked in.

```bash
# needs the GitHub CLI (gh) for a private repo; use curl for a public one
gh release download --repo aligfellow/xyzedit --pattern '*.tar.xz'
tar -xf xyzedit-*-linux-x86_64.tar.xz
./xyzedit-*/bin/xyzedit molecule.xyz          # or add its bin/ to PATH
```

For `:o` optimization, also put an [xTB binary](#xtb-for-geometry-optimization) on your `PATH`.

### Build from source (any platform, older Linux, clusters)

```bash
git clone <repo> && cd xyzedit
pixi run build            # builds build/bin/xyzedit (+ xyzedit-x11 on Linux)

./build/bin/xyzedit molecule.xyz        # GUI
./build/bin/xyzedit-x11 molecule.xyz    # lightweight X11 (Linux)
```

Prebuilt tarballs target the current LTS (glibc 2.39); on older systems / HPC clusters build from source. See [Build](#build) for details and [Cluster notes](#cluster-notes).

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
- **Interactive GUI (`xyzedit`):** menu-driven sidebar (File / View / Fragment / Optimise / Preferences / Help), each opening a panel; every button runs the same command as its keypress. Fragment merge/swap modes, a distance/angle/torsion slider (Edit), and method/level optimisation controls
- **Appearance preferences** (atom size, bond width/colour, outline, fog, spherical atom gradients, base16 dark/light theme) editable live and saved to `~/.config/xyzedit/config`

## Build

### With [pixi](https://pixi.sh) (recommended)

[pixi](https://pixi.sh) provides a reproducible, project-local build environment from a
committed lockfile — no global conda env, no manual dependency hunting.

```bash
# 1. Install pixi (once): https://pixi.sh/latest/#installation
curl -fsSL https://pixi.sh/install.sh | sh

# 2. Build, test, package
pixi run build       # configure + build (Ninja) into build/
pixi run test        # ctest
pixi run package     # cpack -> build/xyzedit-<version>-linux-x86_64.tar.xz
```

`pixi run build` fetches RDKit (C++ libs + headers) and Boost from conda-forge into a
project-local `.pixi/` env, then builds. **FLTK 1.4 is built from source** via CMake
`FetchContent` and statically linked — no system FLTK needed. Only the base desktop stack
(glibc, X11, cairo/pango) must be present. Use `pixi shell` for an interactive dev shell.

### Without pixi

You can build against system/other-managed dependencies directly with CMake:

```bash
cmake -B build            # add -DWITH_RDKIT=OFF to skip SMILES
cmake --build build -j
```

Needs a C++20 compiler, CMake ≥ 3.18, and X11 dev headers. RDKit (for `:smi`) is
auto-detected from `$CONDA_PREFIX`/`/usr`; without it, `:smi` is disabled but element
input and XYZ fragments still work. FLTK 1.4 is built from source by default; to use a
prebuilt FLTK instead, pass `-DFLTK_LIB=/path/to/libfltk.so` (optionally with
`-DFLTK_INCLUDE_DIR=...`).

### Build outputs

```
build/bin/xyzedit       — FLTK GUI version (primary frontend, all platforms)
build/bin/xyzedit-x11   — pure X11, keyboard-driven (Linux only)
```

### xTB for geometry optimization

The `:o` command shells out to the [xTB](https://github.com/grimme-lab/xtb) binary,
resolved from `PATH` at runtime (nothing is compiled into xyzedit). Recommended: grab a
prebuilt, statically-linked binary from the
[grimme-lab/g-xtb releases](https://github.com/grimme-lab/g-xtb/tree/main/binaries)
(Linux/macOS/Windows), extract it, and put its `bin/` on your `PATH`:

```bash
tar xf xtb-6.7.1-gxtb-*-linux-x86_64.tar.xz
export PATH="$PWD/xtb-6.7.1/bin:$PATH"     # persist in your shell rc
```

That build doubles as classic xTB (GFN-FF/GFN2) **and** g-xTB (`:o gxtb`), needs no
parameter files, and is found automatically inside `pixi run`/`pixi shell` (which inherit
your `PATH`). Any xTB ≥ 6.6 works for GFN-FF/GFN2; `gxtb` specifically needs a g-xtb build.

### Portable tarball (Linux)

`pixi run package` (or `cpack` from `build/`) produces a self-contained tarball that runs
with no pixi/conda/toolchain: RDKit/Boost are bundled in `lib/` (found via
`$ORIGIN/../lib`), FLTK is statically linked, and `data/fragments` installs under
`share/xyzedit`.

```
xyzedit-<version>-linux-x86_64/
├── bin/{xyzedit, xyzedit-x11}
├── lib/            # bundled RDKit + Boost closure
└── share/xyzedit/fragments/
```

Only the base desktop stack (glibc, X11, cairo/pango, OpenGL) is assumed on the target.
`xtb` remains an external `PATH` dependency (install separately, above).

### Cluster notes

- **Generator mismatch** (`Does not match the generator used previously: Unix Makefiles`):
  a stale `build/` from an older Makefile build. Remove it once: `rm -rf build && pixi run build`.
- **Network filesystem**: pixi warns and auto-redirects its cache off NFS/Lustre/GPFS to
  local `/tmp` — that's expected and fine. To make it permanent, set `PIXI_CACHE_DIR` to a
  local path. Also recommended on clusters: keep the env off the shared FS with
  `pixi config set detached-environments true` (this also avoids a CMake "prefixed in the
  source directory" error when old system graphics libs pull the env into FLTK's build).
- **Old glibc**: prebuilt tarballs won't run (they target glibc 2.39); build from source with
  `pixi run build`. The lightweight `xyzedit-x11` is ideal here.

## Usage

```
xyzedit [options] [file.xyz]        # GUI (primary)
xyzedit-x11 [options] [file.xyz]    # lightweight X11 (Linux)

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