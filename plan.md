# xyzedit: Lightweight Molecular Editor

## Context

Replace browser-based `builder_v8` with a fast, native molecular editor for XYZ files. Works over SSH to clusters (single static binary). Like `v` but with editing. Not Avogadro.

## Stack

- **Language**: C++17
- **UI**: FLTK 1.4 (static binary, works anywhere with X11). GTK4 UI possible later via swappable UI layer.
- **Chemistry**: RDKit C++ (conda `molecule-env` for build; statically link for portable binary)
- **Data**: VDW radii from xyzgraph, CPK colors from xyzrender
- **Location**: `~/Documents/Codes/xyzedit/`

## Layout

```
+--xyzedit - mol.xyz [modified]------------------------------------+
| File  Edit  View  Tools                                           |
| [Open][Save][+H][Del][Bond][Unbond][Opt][Undo][Redo]             |
+------------------------------+------------------------------------+
|                              | Fragment                            |
|                              | +--------------------------------+ |
|   Main Molecule Viewport     | |   fragment viewport             | |
|   (custom dark, CPK atoms)   | |                                 | |
|                              | +--------------------------------+ |
|      o--o--o                 | SMILES: [________] [Generate]      |
|         |                    | Library: [CH3 v]   [Load]          |
|         o                    | Hot atom: C2 (click to pick)       |
|                              | [Merge at selected >]              |
|                              +------------------------------------+
|   dist(C3-C4) = 1.528 A     | Geometry                           |
|                              | Distance: [====|====] 1.528 A      |
|                              | (select 3 atoms for angle)         |
|                              | (select 4 atoms for torsion)       |
+------------------------------+------------------------------------+
| :                                                 VIEW  C3,C4     |
+-------------------------------------------------------------------+
```

- Dark viewport background, CPK colored atoms
- Right panel: fragment viewport + geometry sliders (context-sensitive)
- Bottom bar: command input + mode/selection info
- Custom flat-style FLTK buttons with dark theme
- **Depth fogging**: atoms further from camera fade toward background color (linear fog).
  Enhances 3D perception, especially for large molecules. Fog intensity proportional to
  Z-depth after rotation. Near atoms: full color. Far atoms: blended toward bg (#1a1a2e).

## Interaction

### Mouse
- **Left click** atom: select/deselect (yellow highlight ring)
- **Shift+click**: add to selection
- **Drag background**: rotate molecule
- **Scroll**: zoom
- **Right click**: context menu (delete, add H, info)

### Toolbar buttons
Open, Save, Save As, Add H, Delete, Bond, Unbond, Optimize, Undo, Redo

### Sidebar sliders (context-sensitive)
- 2 atoms selected -> **distance slider** appears (range: current +/- 2 A)
- 3 atoms selected -> **angle slider** appears (0-180 deg)
- 4 atoms selected -> **torsion slider** appears (-180 to 180 deg)
- Dragging slider moves downstream atoms in real-time
- Spin box next to slider for exact values

### Keyboard shortcuts
- `n` atom numbers, `b` bonds, `l` lengths
- `d` delete selected, `+`/`-` nudge geometry
- `Ctrl+Z` undo, `Ctrl+Y` redo, `Ctrl+S` save
- `:` enter command mode

### Command bar (`:` for power users)
```
:dist 3 4 1.54    exact distance
:ang 3 4 5 120    exact angle
:tor 1 2 3 4 60   exact torsion
:smi CCO          load from SMILES
:a C 3            add carbon at atom 3
:w newfile.xyz    save as
:e other.xyz      open file
:q                quit
```

## Key Behaviors

### Ring editing
- **Detect** if selected atoms are in the same ring (DFS cycle detection)
- **Refuse** the geometry edit, display warning in status bar: "Cannot adjust: atoms 3-4 are in a ring"
- No popup - just status bar message (less intrusive)
- User can `:unbond` to break ring, edit, `:bond` to reform, then `:opt` to relax

### Partial optimization (fragment-only)
- When user runs `:opt` or clicks Optimize after a merge/edit:
  - **Freeze** all original main molecule atoms
  - **Optimize** only the newly added fragment atoms + junction bond neighbors
  - RDKit UFF supports fixed atoms via `ForceField::fixedPoints()`
- User can force full optimization with `:opt all`

### Hydrogen addition (hybridization-aware)
- When user clicks [+H] or runs `:addh`:
  1. Build RDKit RWMol from current coords + bond graph
  2. RDKit `MolOps::addHs()` determines hybridization (sp3->tet, sp2->trigonal planar, sp->linear)
  3. If atom already has terminal H atoms, reposition them to correct geometry
  4. Run partial UFF optimization on just the H atoms (freeze everything else)
  5. Extract new coordinates back to our Molecule

### Downstream atom movement
When editing distance/angle/torsion:
```
1. Remove edge i-j from bond graph
2. Flood-fill from both sides
3. If both sides reach all atoms -> RING -> refuse edit, show warning
4. Otherwise: move the SMALLER component as a rigid body
5. For distance: translate along i->j vector
6. For angle: rotate around axis perpendicular to i-j-k plane
7. For torsion: rotate around j->k axis
```

### Fragment workflow
1. Type SMILES or pick from library dropdown -> fragment appears in fragment viewport
2. Click atom in fragment viewport -> "hot atom" selected (highlighted red)
3. Click atom in main viewport -> "target atom" selected (highlighted green)
4. Click [Merge]:
   a. Compute open bonding direction at target (away from existing bonds)
   b. Align fragment approach direction to match
   c. Translate fragment so hot_atom -> target at correct bond length
   d. Remove hot_atom, connect fragment to target
   e. Partial UFF optimization (fragment atoms only)
   f. Redetect bonds

### Fragment merge test (core, no UI)
Validate merge logic with a concrete chemical example:
```
MeOH (methanol):       CH3 fragment:
  C-O-H + 3H             C + 3H (hot atom = C)

Target atom = one of MeOH's methyl H atoms.
Merge should:
  1. Remove the target H from MeOH
  2. Remove the hot atom (C) from fragment — its 3H remain
  3. Bond fragment's parent (the 3H) to MeOH's C at the H's former position
  4. Result: C-C-O-H = ethanol (EtOH), 9 atoms total

Assertions:
  - atom count: 9 (2C + 1O + 6H)
  - C-C bond exists between original C and new C
  - O still bonded to original C
  - no orphan atoms (all atoms in one connected component)
  - C-C distance ≈ 1.54 A (after partial opt)
```
This test exercises the full merge pipeline in `fragments.cpp` without UI.

## Architecture

```
~/Documents/Codes/xyzedit/
├── src/
│   ├── core/                      # LOGIC LAYER (zero UI dependency)
│   │   ├── molecule.h/.cpp        # Atom, Molecule, bond adjacency
│   │   ├── editor.h/.cpp          # Edit operations, geometry changes
│   │   ├── graph.h/.cpp           # Adjacency, downstream, ring detection
│   │   ├── xyz_io.h/.cpp          # XYZ read/write
│   │   ├── elements.h/.cpp        # VDW radii, CPK colors, symbols
│   │   ├── smiles.h/.cpp          # RDKit: SMILES->3D, addHs, UFF
│   │   ├── fragments.h/.cpp       # Fragment load, merge algorithm
│   │   ├── history.h/.cpp         # Undo/redo (molecule snapshots)
│   │   ├── commands.h/.cpp        # Parse ":dist 3 4 1.54" -> editor
│   │   └── math3d.h               # Vec3, matrices, projection
│   │
│   ├── ui/                        # FLTK UI LAYER
│   │   ├── app.h/.cpp             # Main window, menus, toolbar
│   │   ├── mol_viewport.h/.cpp    # Molecule rendering + atom picking
│   │   ├── frag_panel.h/.cpp      # Fragment viewport + controls
│   │   ├── geom_panel.h/.cpp      # Geometry sliders (distance/angle/torsion)
│   │   ├── command_bar.h/.cpp     # Status + command input
│   │   └── theme.h/.cpp           # Dark theme, colors
│   │
│   └── main.cpp
│
├── data/
│   └── fragments/                 # Pre-built XYZ fragments
│       ├── CH3.xyz
│       ├── OH.xyz
│       ├── NH2.xyz
│       ├── phenyl.xyz
│       ├── COOH.xyz
│       └── ...
│
├── tests/
│   ├── test_molecule.cpp
│   ├── test_graph.cpp
│   ├── test_editor.cpp
│   └── test_xyz_io.cpp
├── CMakeLists.txt
├── Makefile                   # convenience: make, make test, make format
├── .clang-format
└── .clang-tidy
```

### Why this separation matters
- `core/` compiles and tests WITHOUT FLTK (pure logic, unit testable)
- `ui/` wraps core with FLTK widgets
- If you ever want a raw X11/keyboard-only version or GTK4 version, just replace `ui/`
- Each file is one class, one responsibility

### Core data structures

```cpp
// core/molecule.h
namespace xyzedit {

struct Atom {
    int Z;                   // atomic number
    double x, y, z;          // Angstroms
    std::string symbol;      // "C", "N", etc.
};

class Molecule {
public:
    std::vector<Atom> atoms;
    std::vector<std::vector<int>> adj;   // bond adjacency list
    std::string filename;
    bool modified = false;

    // Atoms
    int  add_atom(int Z, double x, double y, double z);
    void remove_atom(int idx);

    // Bonds
    void add_bond(int i, int j);
    void remove_bond(int i, int j);
    bool has_bond(int i, int j) const;
    void detect_bonds();

    // Geometry queries
    double distance(int i, int j) const;
    double angle(int i, int j, int k) const;
    double torsion(int i, int j, int k, int l) const;

    // Geometry editing
    // Returns false + error message if ring detected
    struct EditResult { bool ok; std::string msg; };
    EditResult set_distance(int i, int j, double dist);
    EditResult set_angle(int i, int j, int k, double deg);
    EditResult set_torsion(int i, int j, int k, int l, double deg);

    // Graph
    std::vector<int> downstream(int from, int to);
    bool in_same_ring(int i, int j) const;

    // I/O
    static Molecule from_xyz(const std::string& path);
    void to_xyz(const std::string& path) const;
};

} // namespace xyzedit
```

## Data Sources

### VDW Radii
`~/Documents/Codes/xyzgraph/src/xyzgraph/data/vdw_radii.json`
Bohr -> Angstrom (x 0.529177). Embed as `constexpr double VDW[119]`.

### CPK Colors
`~/Documents/Codes/xyzrender/src/xyzrender/colors.py` (`_CPK` array)
Embed as `constexpr uint32_t CPK[119]`.

### Element Symbols
`~/Documents/Codes/xyzgraph/src/xyzgraph/data/atom_symbols.json`

## CLI Modes

```
./xyzedit mol.xyz             # FLTK GUI (default)
./xyzedit mol.xyz --minimal   # raw X11, keyboard-only (like v but with editing)
```

Both modes use identical `core/` logic. The `--minimal` mode uses a separate `ui_x11/` layer.
Architecture supports this because `core/` has zero UI dependency.

## RDKit C++ Setup

Headers and shared libraries available in conda `molecule-env`:
```
Headers:   /home/ali/bin/miniconda3/envs/molecule-env/include/rdkit/
Libraries: /home/ali/bin/miniconda3/envs/molecule-env/lib/libRDKit*.so
```

Must `conda activate molecule-env` before building.

## Dev Setup

```bash
pacman -S clang cmake catch2    # one-time install
```

- **clang**: provides clang-format (auto-formatter) + clang-tidy (linter)
- **cmake**: build system
- **catch2**: test framework (header-only, simple)

### Dev workflow
```bash
make                  # build
make test             # run tests (core/ only, no UI tests)
make format           # auto-format all source files
make debug            # build with address sanitizer (catches memory bugs)
```

### Testing approach
- Test `core/` logic only (Molecule, Editor, Graph, XYZ I/O)
- No UI tests - FLTK tested by running the app
- Tests use Catch2: `TEST_CASE("name") { REQUIRE(expr); }`
- Start with basic tests, improve coverage over time

### Compiler flags
- Dev build: `-Wall -Wextra -fsanitize=address` (catch bugs early)
- Release build: `-O2` (fast, no sanitizers)

## Build System (CMakeLists.txt)

```cmake
cmake_minimum_required(VERSION 3.18)
project(xyzedit LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)

find_package(FLTK REQUIRED CONFIG)
find_package(X11 REQUIRED)

set(RDKIT_ROOT "$ENV{CONDA_PREFIX}" CACHE PATH "RDKit root")
include_directories("${RDKIT_ROOT}/include/rdkit")
link_directories("${RDKIT_ROOT}/lib")

# Core library (no UI deps)
file(GLOB CORE_SRC "src/core/*.cpp")
add_library(xyzedit_core STATIC ${CORE_SRC})
target_link_libraries(xyzedit_core
    RDKitGraphMol RDKitSmilesParse RDKitFileParsers
    RDKitDistGeomHelpers RDKitDistGeometry
    RDKitForceField RDKitForceFieldHelpers
    RDKitMolOps RDKitRDGeneral RDKitRDGeometryLib
    m)

# FLTK executable
file(GLOB UI_SRC "src/ui/*.cpp" "src/main.cpp")
add_executable(xyzedit ${UI_SRC})
target_link_libraries(xyzedit xyzedit_core fltk::fltk ${X11_LIBRARIES})
```

Build: `conda activate molecule-env && mkdir build && cd build && cmake .. && make`
Deploy: `scp build/xyzedit cluster:~/bin/`

## Phase 0: Project Setup

```bash
# 1. Install dev tools
pacman -S clang cmake catch2

# 2. Create project directory (already done if reading this file)
cd ~/Documents/Codes/xyzedit

# 3. Initialize git
git init
git add .
git commit -m "Initial project structure with plan and CLAUDE.md"

# 4. Create source directory structure
mkdir -p src/core src/ui data/fragments tests

# 5. Activate conda for RDKit headers
conda activate molecule-env
```

## Implementation Phases

### Phase 1: Core + basic viewport
`molecule, xyz_io, elements, math3d, app, mol_viewport, theme, main`
Load XYZ, render atoms+bonds, rotate/zoom. Dark theme.

### Phase 2: Selection + picking + status bar
`picker (in mol_viewport), command_bar`
Click atoms, highlight, show info. Status bar.

### Phase 3: Editing + toolbar + undo
`editor, history, graph, app toolbar`
Delete, add/remove bond, undo/redo. Ring detection + warnings.

### Phase 4: Geometry sliders
`geom_panel, editor geometry methods`
Distance/angle/torsion sliders in sidebar. Downstream movement.

### Phase 5: Fragments + SMILES
`smiles, fragments, frag_panel`
Fragment viewport, SMILES input, merge, partial UFF.

### Phase 6: Hydrogen + polish
`smiles (addHs), editor`
Hybridization-aware H placement. Help overlay. File chooser dialogs.

### Phase 7: Minimal X11 mode
`ui_x11/` layer - raw X11, keyboard-only, vim-style. `--minimal` CLI flag.

## Verification

1. `conda activate molecule-env && mkdir build && cd build && cmake .. && make`
2. `./xyzedit test.xyz` -> dark window, molecule rendered, rotate/zoom
3. Click atoms -> selection, sidebar shows distance
4. Drag distance slider -> atoms move, downstream preserved
5. Ring atoms -> "Cannot adjust: ring detected" in status
6. Fragment panel: SMILES -> generate -> pick hot atom -> merge -> partial opt
7. [+H] -> hydrogens placed at correct geometry
8. `:w out.xyz` -> correct XYZ saved
9. `scp xyzedit cluster:~/bin/ && ssh -X cluster xyzedit mol.xyz` -> works
