# xyzedit packaging — finalized plan

Companion to `PACKAGING.md` (the brief). This is the **agreed plan** to execute,
reflecting the decisions made 2026-07-03.

## Decisions (locked)

- **RDKit:** *tarball, always with RDKit.* Every release is a tarball containing the
  binary + a `lib/` folder holding **only the runtime closure** we actually load
  (measured: **31 libs / ~17 MB** RDKit+Boost, vs 234 libs / 37 MB for the full
  install). No no-RDKit variant. `:smi` always works out of the box.
  - Headers are **build-time only** and ship nothing. `smiles.cpp` is the only RDKit
    consumer (7 headers). CI's build env needs RDKit dev headers + Boost headers; the
    artifact needs none.
  - The bundle is **ldd/otool/dumpbin-driven**, not a copy of the RDKit tree — only the
    loader's real closure goes into `lib/`.
  - Static RDKit (single-file-with-SMILES) is an explicit *later* upgrade, not now.
- **xTB:** external runtime dependency found on `PATH` (`xtb`/`xtb.exe`). No compiled-in
  build-machine path in release builds. Windows `:o` gated off in v1 (subprocess uses
  POSIX `fork`; documented).
- **Root symlinks** `xyzedit` / `xyzedit-gui` → **keep** as local convenience symlinks
  into `build/`. (They dangle until a local build / on fresh clones — accepted.)
- **build14/** → remove from git (accidentally committed, 79 files / ~2 MB of CMake
  artifacts). `build/` remains the single live, gitignored build dir.

## Phase A — repo cleanup (safe, reversible)

1. `git rm -r --cached build14/`, delete the directory, add `build14/` (and a
   `build*/` guard) to `.gitignore`. Verify `git status` clean and `build/` still works.
2. Leave root symlinks as-is (decision above). No change.

## Phase B — portability refactors (each independently build+test verified)

3. `src/core/paths.cpp`: add `platform_executable_path()` with
   `#ifdef __APPLE__` (`_NSGetExecutablePath`) / `_WIN32` (`GetModuleFileNameW`) /
   else (`/proc/self/exe`). `resolve_data_dir` searches installed layout
   (`<exe>/../share/xyzedit/fragments`) **and** dev layout (`<exe>/../data/fragments`).
4. xTB PATH resolution: replace `std::system("command -v xtb")` in
   `src/core/optimizer.cpp` with a portable `find_on_path("xtb")` (splits `PATH` on
   `:`/`;`, checks `xtb` and `xtb.exe`). Remove compiled-in `XTB_BINARY_PATH` from
   release path (optional dev-only cache override may remain).
5. Verify all 86 Catch2 tests green after each change.

## Phase C — CMake install + CPack

> **Status (Linux done):** `install()` + CPack TGZ landed; `cmake/bundle_linux_libs.cmake.in`
> bundles the RDKit/Boost/FLTK/ICU closure into `lib/` (ldd-driven, allowlisted, no
> patchelf — conda libs carry `RPATH=$ORIGIN/.`). Verified in a clean conda-free env:
> ldd fully resolves, GUI launches. macOS/Windows bundling still TODO.

6. Rewrite the stale FLTK detection block (drop the "prefer conda FLTK" comment; use
   system/CI FLTK ≥1.4; consider FetchContent later).
7. `install(TARGETS xyzedit xyzedit-gui RUNTIME DESTINATION bin)` +
   `install(DIRECTORY data/fragments DESTINATION share/xyzedit/fragments)`.
   Per-platform install rpath: `$ORIGIN/../lib` (Linux), `@loader_path/../lib` (macOS),
   DLLs beside exe (Windows).
8. `cmake/bundle_rdkit.cmake` `install(CODE ...)` that resolves the RDKit+Boost closure
   at install time (`ldd`/`otool -L`/`dumpbin`) and copies **only** those libs into the
   staged `lib/`, fixing install names on macOS. CPack: TGZ (Linux), DragNDrop (macOS),
   ZIP (Windows).
9. First **local** Linux package + clean-room smoke test (copy tarball to /tmp, no conda
   on PATH, run `--help` and open a bundled `.xyz` under xvfb; confirm fragments resolve
   and `:smi` works from the bundled libs).

## Phase D — CI

10. `.github/workflows/ci.yml` (PRs): Linux build + `ctest` only. Fast feedback.
11. `.github/workflows/release.yml` (on `push: tags: v*`, + `workflow_dispatch`):
    matrix ubuntu-22.04 / macos-13 (x86_64) / macos-14 (arm64) / windows-2022. Per job:
    provision RDKit+Boost+FLTK (conda or vcpkg — decide per platform) → configure+build
    Release → `ctest` → `cpack` → **clean-room smoke test** (fresh dir/container, build
    env removed) → `softprops/action-gh-release` upload.

## Open sub-decisions (resolve during Phase C/D, not blockers now)

- RDKit provider in CI per platform: conda-forge vs vcpkg. (Linux conda is proven;
  macOS/Windows TBD — likely conda-forge for parity.)
- macOS signing/notarization vs documented `xattr -dr com.apple.quarantine`.
- Windows MSVC runtime: `/MT` static vs ship redistributable.
