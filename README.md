# xyzedit

[![CI](https://img.shields.io/github/actions/workflow/status/aligfellow/xyzedit/ci.yml?branch=main&logo=github&label=CI)](https://github.com/aligfellow/xyzedit/actions/workflows/ci.yml)
[![License](https://img.shields.io/github/license/aligfellow/xyzedit)](https://github.com/aligfellow/xyzedit/blob/main/LICENSE)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-blue.svg)](https://en.cppreference.com/w/cpp/20)
[![Built with pixi](https://img.shields.io/badge/built%20with-pixi-e5b31b?logo=condaforge&logoColor=white)](https://pixi.sh)

A fast, keyboard-driven molecular editor for XYZ files. Build and edit structures through a vim-style `:` command bar; a sidebar exposes the same actions as buttons. Lightweight, fast locally and over SSH.

- **`xyzedit`** — the GUI (Linux, macOS), the primary frontend.
- **`xyzedit-x11`** — a pure-X11 build for clusters and SSH (Linux only).

## Features

- **`:` commands** — select, measure, edit, add/remove atoms, add or merge fragments, and optimise,
  with command history (↑/↓) and `@:` to repeat the last one.
- **Buttons too** — the sidebar (File / View / Fragment / Optimise / Preferences) runs the
  same commands, so keyboard and mouse are interchangeable.
- **Geometry** — query or set a distance, angle, or torsion; nudge with `+`/`-`.
- **Fragment building** — from SMILES (`:smi c1ccccc1`), a bare element (`:atom Mn`), or the
  built-in library, snapping onto a chosen atom.
- **Hydrogens & bonds** — geometric H placement for any coordination; VDW-based bond
  perception you can re-run or edit by hand.
- **Optimisation** — relax the whole molecule or just the selection with xTB
  (GFN-FF / GFN2 / g-xTB) via `:o`.
- **Trajectories & multi-file** — multi-frame files (and `xyzedit *.xyz`, or `-v` for
  anything) open in **read mode**: Enter/Backspace step frames and files, Space plays,
  the sidebar gets out of the way; `i` (or the **Edit | Read** switch, top right)
  toggles back to editing. `:n` / `:p` / `:j` work everywhere.
- **Appearance** — atom size, bonds, fog, and gradients, plus dark/light themes, saved to config.

## Examples

```
:s 1-5            select atoms 1–5            :d 1 2 1.54     set the 1–2 distance to 1.54 Å
:smi c1ccccc1     load benzene as a fragment  :a 1 2 3 109.5  set an angle
:atom Mn          make a saturated Mn centre  :t 1 2 3 4 180  set a torsion
:m 7              merge the fragment at atom 7 :add 8 0 0      add it at Cartesian coordinates
:o                relax the current selection  :o all gfn2     full GFN2 optimisation
```

Type `:help` (or `:`) in the app for the full list, or see the tables below.

## Commands

Every command has a short and long form (e.g. `:d` = `:dist`). Indices are 1-based; many
commands act on the current selection when no atoms are given.

| Command | Action |
|---------|--------|
| `:s i [i...]` | Select (`:s 1-5`, `:s 1,3,8`, `:s *`, `:s none`) |
| `:d i j [val]` | Distance — query, or set to `val` Å |
| `:a i j k [val]` | Angle — query or set (degrees) |
| `:t i j k l [val]` | Torsion — query or set (degrees) |
| `:b [i j]` | Toggle a bond (uses the selection if no args) |
| `:bonds` | Re-detect all bonds from geometry |
| `:swap sym [i]` | Swap an element in place (bonds unchanged) |
| `:ah [i...]` / `:dh [i...]` | Add / remove hydrogens |
| `:del [i...] \| *` | Delete atoms (`:del *` clears all) |
| `:atom sym [i]` | Make a saturated atom fragment (or merge at atom `i`) |
| `:smi SMILES` | Load a SMILES fragment |
| `:smi` | Print the current molecule as SMILES (needs RDKit) |
| `:f name\|path\|help\|clear` | Load a fragment from the library or an XYZ file |
| `:i [i]` | Invert a stereocentre (`:inv` also works) |
| `:mi` | Mirror the whole molecule — the enantiomer |
| `:h [i]` / `:hh [i]` | Set the hot atom / cycle the expendable H (or heavy) atom |
| `:m i` | Merge the loaded fragment at atom `i` |
| `:add [x y z]` | Add the loaded fragment without bonding; click to place, or give its centroid |
| `:o [all] [gfnff\|gfn2\|gxtb] [n=N] [c=N] [m=N] [l=level]` | Geometry optimisation ([details](#geometry-optimisation-o)) |
| `:w [file]` / `:e file(s)` | Save / open (Tab-completes paths; globs open several: `:e conf*.xyz`, flip with `:n`/`:p`) |
| `:n [N]` / `:p [N]` / `:j N` | Next / previous / jump to frame (falls through to the next file at a boundary) |
| `:r` / `:read` | Toggle read mode — read-only trajectory viewing |
| `:play [fps]` | Play frames (0.2–60 fps; `Space` pauses) |
| `:sb` | Toggle the sidebar (any mode; menu items toggle it too) |
| `@:` | Repeat the last command |
| `:q` | Quit (`:q!` force, `:wq` save + quit) |

## Keyboard & mouse

| Input | Action |
|-------|--------|
| `:` | Command bar (↑/↓ history; Tab completes paths and fragment names — names starting with `.` or `__` are skipped unless you type the leading `.`/`_`) |
| `Esc` | Clear selection / cancel (also cancels a running `:o`) |
| left-drag | Box-select atoms |
| right / middle-drag, arrows | Rotate |
| `wasd` | Pan |
| scroll, `1` / `2` | Zoom |
| `+` / `-` | Nudge the active distance/angle/torsion |
| `3` / `4`, `5` / `6` | Font size, atom size |
| `7` / `8`, `9` / `0` | Bond width, outline width |
| `n` / `t` / `b` / `l` | Toggle atom numbers / element symbols / bonds / bond lengths |
| `g` / `G` | Grow / shrink the selection |
| `z` | Print the current XYZ to stdout |
| `v` / `i` | Enter read mode / back to editing |
| `Enter` / `Backspace` | Next / previous frame (read mode) |
| `Space`, `+` / `-` | Play/pause frames, playback speed (read mode) |
| `Ctrl+Z` / `Ctrl+Y` | Undo / redo |
| `Cmd+C` / `Cmd+V` (macOS), `Super+C` / `Super+V` (Linux), `Ctrl+C` / `Ctrl+V` (also supported) | Copy / paste selected atoms |

The atom clipboard works across files and trajectory frames within the app. Paste keeps
the copied coordinates and bonds between copied atoms, and selects all pasted atoms.
In read mode, press `i` to enable pasting; undo removes the paste in one step.

## Fragment building

1. Load a fragment: SMILES (`:smi c1ccccc1`), an element (`:atom Mn`), or from the library /
   a file (`:f` lists the library; `:f /path/to/frag.xyz` loads one).
2. Pick the **hot atom** — click it in the fragment view (gold ring), or `:h idx`. Click again
   (or `:h`) to cycle which hydrogen is the expendable one (red ring). For heavy leaving groups
   (Br, Cl, …) use `:hh` to cycle a heavy expendable atom instead.
3. Click the target atom in the main view — the fragment snaps on, the expendable atom is
   removed, and the new atoms are selected.
4. Optionally relax the join with `:o`.

To add a disconnected molecule instead, click **Add** (or run `:add`); `:add x y z` places its
centroid at exact coordinates.

Library fragments live in `data/fragments/` (methyl, phenyl, cyclohexane, COOH, CF3, CN,
amide, imidazole, and more).

## Geometry optimisation (`:o`)

Runs [xTB](https://github.com/grimme-lab/xtb) with the FIRE engine. xyzedit finds `xtb` on
your `PATH` at runtime — nothing is baked in.

**Getting xTB:** download a prebuilt binary from the
[grimme-lab/g-xtb releases](https://github.com/grimme-lab/g-xtb/tree/main/binaries), extract
it, and put its `bin/` on your `PATH`. That build does classic xTB (GFN-FF / GFN2) **and**
g-xTB, so `:o gxtb` works too.

| Argument | Meaning | Default |
|----------|---------|---------|
| `all` | Optimise every atom (else just the selection) | selection |
| `gfn2` / `gxtb` | Method (else GFN-FF) | `gfnff` |
| `n=N` | Threads (also the Preferences → Cores box, saved to config) | `4` |
| `c=N` / `m=N` | Charge / spin multiplicity | neutral / electron parity |
| `l=LEVEL` | Convergence: `crude`…`extreme` | `loose` |

With atoms selected, only those move and the rest are constrained — handy for relaxing a
freshly merged fragment (which is auto-selected). Press **Esc** to cancel; the geometry is
restored. With no `m=N`, multiplicity is inferred from electron-count parity; charge stays
neutral unless `c=N` is given.

```
:o                 GFN-FF, relax the selection
:o all             GFN-FF, whole molecule
:o gfn2 l=tight    GFN2, tight convergence
:o gxtb            g-xTB
:o all c=1 m=2     charge +1, doublet, whole molecule
```

## Theming

The whole UI is driven by a [base16](https://github.com/chriskempson/base16) palette, chosen
from **Preferences → Theme** (Nord, Catppuccin, Gruvbox, Dracula, Solarized, One Dark, and
light/dark, plus your own). Preferences also picks the **highlight** accent, **bond** and
**outline** colours, the shading, and **Atom colours** — `CPK` or `themed` (CPK graded subtly
toward the palette while keeping each element's hue; any element you override stays exact).

The override files below are read at startup and **live-reloaded** on edit (checked ~1s), so you
can tweak a file and watch the app update.

**A custom UI theme** — drop a 16-colour base16 palette in `~/.config/xyzedit/themes/<name>.theme`;
the filename (`mytheme`) becomes its Theme-dropdown entry:

```ini
# ~/.config/xyzedit/themes/mytheme.theme   (base00 darkest bg .. base07 lightest fg;
base00 = 1e1e2e   # base08..0F are accents: red, orange, yellow, green, cyan, blue, magenta, brown)
base01 = 181825
base02 = 313244
...                # all 16 (base00..base0F) required
base0A = f9e2af    # yellow accent — used for the selection highlight
```

**Atom colours** — override individual elements in `~/.config/xyzedit/elements`; anything not
listed keeps its standard CPK colour:

```ini
# ~/.config/xyzedit/elements
H  = EEEEEE        # SYMBOL = RRGGBB
C  = 3a3a3a
Fe = 33CC33
```

**Bond / outline colours** — set from Preferences, or in `~/.config/xyzedit/config`:

```ini
bond_color    = 0xFF8800
outline_color = 0x101010
```

## Install

### Prebuilt binaries (Linux x86_64, macOS arm64)

Grab a self-contained tarball from [Releases](https://github.com/aligfellow/xyzedit/releases) —
RDKit/Boost are bundled and FLTK is baked in, so it runs with no toolchain.

```bash
# check Releases for the current version; macOS: swap linux-x86_64 -> macos-arm64
curl -LO https://github.com/aligfellow/xyzedit/releases/download/v0.4.10/xyzedit-0.4.10-linux-x86_64.tar.xz
tar -xf xyzedit-*.tar.xz
./xyzedit-*/bin/xyzedit molecule.xyz          # or add its bin/ to PATH
```

**Windows:** use [WSL](https://learn.microsoft.com/windows/wsl/) and follow the Linux steps —
the Linux build runs natively there, `:o`/xTB included.

### Build from source

Uses [pixi](https://pixi.sh) for a reproducible environment (RDKit/Boost from conda-forge;
FLTK built from source):

```bash
curl -fsSL https://pixi.sh/install.sh | sh      # once
git clone <repo> && cd xyzedit
pixi run build        # -> build/bin/xyzedit (+ xyzedit-x11 on Linux)
pixi run test         # ctest
pixi run package      # -> a self-contained tarball
```

Prebuilt tarballs target current desktop Linux (glibc 2.39); on older systems or clusters,
build from source — one `pixi run build`. To use a system/prebuilt FLTK instead of the
source build, pass `-DFLTK_LIB=/path/to/libfltk`.

## References

- van der Waals radii: J. Charry and A. Tkatchenko\*, *J. Chem. Theory Comput.* 2024, **20**, 7469–7478. [doi](https://doi.org/10.1021/acs.jctc.4c00784).
- Bond perception from [**xyzgraph**](https://github.com/aligfellow/xyzgraph): A.S. Goodfellow\* and B.N. Nguyen, *J. Chem. Theory Comput.*, 2026, **22**, 2348–2357. [doi](https://doi.org/10.1021/acs.jctc.5c02073)
- SMILES and embedding: [**RDKit**](https://github.com/rdkit/rdkit), G. Landrum *et al.*, *Open-source cheminformatics*, [rdkit.org](https://www.rdkit.org).

## Acknowledgements

xyzedit is *heavily* inspired by [**`v`**](https://github.com/briling/v), "A simple X11 molecular viewer" by **Ksenia Briling**
([@briling](https://github.com/briling)). Here we build on the core mechanics, adding editing capabilities and cross-platform GUI.

## Contributors

- [James O'Brien (@JamesOBrien2)](https://github.com/JamesOBrien2) — optimisation integration.

## Licence

xyzedit is released under the [MIT Licence](LICENSE). The prebuilt binary links or
bundles:

- [RDKit](https://github.com/rdkit/rdkit) — BSD-3-Clause
- [FLTK](https://www.fltk.org) — FLTK License (LGPL-2.0 with exceptions)
- [Boost](https://www.boost.org) — BSL-1.0

If you believe anything here is licensed incorrectly, please contact me directly.
