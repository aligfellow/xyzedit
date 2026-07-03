# AGENTS.md

Working notes for AI agents and contributors. Keep it accurate and terse.

## What this is

A keyboard-driven molecular editor for XYZ files with a vim-style `:` command bar.
Two frontends over one core:

- `xyzedit` — the FLTK GUI (Linux, macOS), primary frontend.
- `xyzedit-x11` — a lightweight pure-X11 build (Linux only), for clusters/SSH.

## Layout

- `src/core/` → `xyzedit_core` static lib: parsing, editing, bonds, hydrogens, SMILES
  (RDKit), the xTB optimizer, and the shared render pipeline (`build_scene` in
  `render.cpp`). Both frontends link this — put shared logic here, not in a frontend.
- `src/gui/` (FLTK) and `src/x11/` (Xlib) are thin views. They share `build_scene`,
  `parse_opt_args` (`:o` parsing, in `app_host.cpp`), and `keymap.cpp`.
- `tests/` → Catch2. `data/fragments/` → the fragment library (installed to `share/`).

## Build / test / run

Use **pixi** (reproducible env; RDKit/Boost/Catch2 from conda-forge):

```
pixi run build      # cmake + ninja -> build/bin/
pixi run test       # ctest
pixi run package    # cpack -> a self-contained tarball
```

- FLTK 1.4 is **built from source** (FetchContent, pinned+static) — conda-forge has no 1.4.
- Run a binary directly: `./build/bin/xyzedit file.xyz`.
- Old clusters: the prebuilt tarball is glibc-2.28-compatible (built in manylinux). To
  build from source there, the system gcc must be ≥ 13 (conda RDKit's ABI) —
  `module load gcc/13 && CXX=g++ pixi run build`.

## Conventions

- **No AI attribution in git.** Never add `Co-Authored-By` / "Generated with" to commits
  or PRs. The user owns all code.
- **Workflow:** branch → PR → CI green → squash-merge → delete branch; never commit to
  `main` directly. Check with the user before committing / opening a PR, and again before
  merging — don't self-merge without an explicit go-ahead.
- **Versioning:** bump `project(... VERSION)` in `CMakeLists.txt` (and the README curl URL) by
  **one patch level per change** — `0.4.9 → 0.4.10 → 0.4.11 …`; keep incrementing the patch,
  **never** roll to a new minor (`0.5.0`) after `.9` (that advances versions far too fast).
  If a change is genuinely major (or the user implies it), **ask** whether to bump the major
  (or minor) version instead of just the patch — never make that call unprompted.
  Tag `v*` **deliberately** (that triggers a release build); don't tag every bump.
- **Keep it simple.** Prefer the smallest correct change. Comments are terse and
  load-bearing (explain the non-obvious "why"); no essays, no meta-asides.

## Packaging / CI (the non-obvious bits)

CI (`ci.yml`) and the Linux release (`release.yml`) both build in the
**manylinux_2_28** container (glibc 2.28, gcc-14) so binaries run on old clusters;
glibc is forward-compatible, so one build covers old and new. Load-bearing fixes:

- Link RDKit by absolute path (`find_library`), not `link_directories()` — a global
  `-L` on the env lib dir makes ld pull the env's newer glib and break the link.
- Link `Threads::Threads` (pthread is separate on glibc < 2.34) and the env's
  `libstdc++` (conda RDKit needs newer `GLIBCXX` than an old system ships; we bundle it).
- Link the **system** `libgio` explicitly; strip `.pixi` paths from FLTK's interface
  (both keep the env's graphics out of the way on old systems).
- Lib bundling: Linux is `ldd`-driven (`cmake/bundle_linux_libs.cmake.in`); macOS uses
  `dylibbundler -s $env/lib` (the `-s` is required or it hangs on `@rpath` deps).
- Only RDKit/Boost are bundled; glibc, X11, cairo/pango/glib are system.
- **xtb** is a runtime `PATH` dependency (not linked). Install a
  [g-xtb](https://github.com/grimme-lab/g-xtb) build for GFN-FF/GFN2 **and** `:o gxtb`.
- **Windows:** no native build — use WSL + the Linux build (comp-chem users have WSL).

## Rendering notes

- `build_scene` (shared) does projection, depth-sort, fog (baked into per-atom colour —
  no extra draw ops), and per-atom cel-shade info.
- FLTK atoms are a fixed low-stop cel-shade (2 stops for H, 3 for heavier — element-based
  via `RenderAtom::cel_stops`, so it's zoom-independent and cheap over SSH/X11).
- Bond ends clip to the drawn sphere radius **including `atom_scale`**, so bonds meet
  atoms cleanly at any atom size.
