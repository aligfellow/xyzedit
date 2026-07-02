# Packaging xyzedit — handoff & plan

This is a self-contained brief for the packaging work (start it in a fresh session).
It states the problem, the concrete blockers with file references, how to *explore*
and *check* rigorously, and how to build the CI/release pipeline well.

---

## 0. The goal (what "packaging" means here)

Today xyzedit is built from source in a conda env and ships **one precompiled Linux
x86_64 binary committed to the repo**. The goal:

> **Ship ready-to-run binaries for Linux, macOS, and Windows, built and published
> automatically by CI on each tagged release, that run on a clean machine with no
> conda / no build toolchain.**

Two executables to ship:
- `xyzedit` — pure X11 (Linux/SSH only; no macOS/Windows).
- `xyzedit-gui` — FLTK GUI (all three platforms; **this is the primary frontend**).

Optional features that complicate bundling: `:smi` (RDKit) and `:o` (xTB). Decide
per-feature whether to bundle, require, or degrade gracefully (it already prints
"SMILES disabled" when RDKit is absent).

---

## 1. Current state (read this first)

**Build** (Linux, conda env `xyzedit-build` + **system FLTK 1.4.5**):
```bash
source ~/bin/miniconda3/etc/profile.d/conda.sh && conda activate xyzedit-build
cd build && cmake .. -DFLTK_INCLUDE_DIR=/usr/include -DFLTK_LIB=/usr/lib/libfltk.so
make -j$(nproc) xyzedit xyzedit-gui xyzedit_tests
```
- conda provides **RDKit** (C++ headers+libs), **Boost** headers, **xTB** binary, **Catch2**.
- FLTK is **system 1.4.5** (Cairo/Pango AA). conda's FLTK 1.3 was removed to avoid a
  header/lib mismatch; the GUI now **requires FLTK ≥ 1.4**.
- Tests: `./build/xyzedit_tests` (Catch2, 86 cases). `make test` / ctest also work.

**Dependency map** (what the shipped binary links / needs):
| Dep | How used | Bundle? |
|---|---|---|
| FLTK ≥1.4 | linked (`xyzedit-gui`) | likely bundle or static |
| RDKit + Boost | linked, optional (`HAS_RDKIT`) | heavy — decide (see §3) |
| xTB | **runtime subprocess** (`:o`) | not linked; needs to be on PATH |
| X11/Xlib | linked (`xyzedit` only) | Linux system |
| pcre2-8 | linked with FLTK on some distros | system |
| Catch2 | tests only | not shipped |

---

## 2. The concrete portability blockers (fix these first)

Grep-able, with file references. **These are why a naive `cmake && cpack` won't work.**

1. **Executable-path resolution is Linux-only** — `src/core/paths.cpp:15` uses
   `fs::read_symlink("/proc/self/exe")` to locate `data/fragments` relative to the
   binary. macOS needs `_NSGetExecutablePath()`, Windows needs `GetModuleFileNameW()`.
   → Add a `platform_executable_path()` helper with `#ifdef __APPLE__ / _WIN32 / else`.

2. **Optimizer forks a POSIX process** — `src/core/optimizer.cpp:200` uses `fork()`
   + exec to run xTB. `fork()` doesn't exist on Windows. → Abstract the subprocess
   (POSIX `posix_spawn`/`fork`+`exec` vs Windows `CreateProcessW`), or gate `:o`
   off on Windows initially and ship it Linux/macOS-only.

3. **CMake FLTK detection is stale/conda-first** — `CMakeLists.txt` FLTK block still
   says "prefer conda FLTK (1.4) over system (may be 1.3)"; reality is now **system
   1.4.5**. For CI, use each platform's FLTK cleanly (see §5). Consider `FetchContent`
   to **build FLTK 1.4 from source** so CI doesn't depend on runner-provided versions.

4. **rpath / dynamic-lib loading is Linux-shaped** — targets set
   `INSTALL_RPATH "$ORIGIN/lib"` (Linux). macOS needs `@loader_path/../lib` +
   `install_name_tool`; Windows needs DLLs **next to the .exe** (no rpath concept).

5. **No `install()` / no CPack** — `CMakeLists.txt` has neither. `data/fragments/`
   must be installed next to the binary and found via the fixed exe-path (blocker 1).

6. **No CI** — `.github/workflows/` is empty.

7. **xTB is a runtime binary, not a lib** — `XTB_BINARY_PATH` is compiled in from the
   build machine (`CMakeLists.txt` xTB block) with a PATH fallback. A shipped binary
   must **not** hard-code the build machine's path; rely on PATH + a clear "xTB not
   found, install it for :o" message. Bundling xTB is possible but heavy and has its
   own license — probably document "install xTB separately" instead.

---

## 3. Key decisions to make (before writing CI)

Make these explicitly; they shape everything.

- **RDKit:** bundle (big — 100s of MB of libs), or ship a **no-RDKit** default build
  (`:smi` disabled, XYZ+element fragments still work) plus an optional RDKit build?
  Recommendation: ship **no-RDKit** portable binaries by default (small, no Boost/RDKit
  runtime), and offer a separate "full" build for `:smi`. The code already degrades
  gracefully.
- **FLTK:** build from source via `FetchContent` (reproducible, self-contained) vs
  system/runner FLTK (simpler but version-fragile). Recommendation: **FetchContent
  build FLTK 1.4.x static** → one fewer runtime dep to bundle.
- **xTB:** document as an external runtime dependency (don't bundle). Keep the PATH
  fallback; drop the compiled-in build-machine path for release builds.
- **Static vs dynamic:** prefer static linking of FLTK/RDKit where feasible to minimize
  the bundle; fall back to bundling the .so/.dylib/.dll next to the exe with the right
  rpath/loader path.
- **Windows `:o`:** ship v1 with `:o` disabled on Windows (documented) unless the
  subprocess abstraction (blocker 2) is done.

---

## 4. How to EXPLORE it (methodology — do this before coding)

Don't guess the runtime deps; measure them, on a clean environment.

1. **Enumerate real link-time deps** on each platform:
   - Linux: `ldd build/xyzedit-gui` — note everything not in a base distro image.
   - macOS: `otool -L xyzedit-gui`.
   - Windows: `dumpbin /dependents xyzedit-gui.exe` (or Dependencies.exe GUI).
2. **Prove the "clean machine" failure first**: run the current binary in a **minimal
   container with no conda** (`docker run --rm -v $PWD:/w -w /w ubuntu:22.04 ./xyzedit-gui`)
   and watch it fail on missing libs / missing `data/fragments`. That failure list *is*
   your bundling checklist.
3. **Locate every runtime asset**: `data/fragments/*.xyz` must resolve via the exe path.
   Test by copying only the binary (no repo) to `/tmp` and running it — it should still
   find fragments (it won't today: blocker 1 + no install()).
4. **Audit optional-feature gating**: build with `-DWITH_RDKIT=OFF` and `-DWITH_FLTK=OFF`;
   confirm each degrades cleanly (no missing symbols, clear messaging).
5. **Version-check FLTK/RDKit** available on GitHub-hosted runners (ubuntu-latest,
   macos-latest, windows-latest) vs what we need — decide FetchContent vs system per §3.

---

## 5. How to do it WELL — the pipeline

### 5a. CMake: install + CPack
- Add `install(TARGETS xyzedit xyzedit-gui RUNTIME DESTINATION bin)`.
- Add `install(DIRECTORY data/fragments DESTINATION share/xyzedit/fragments)` **and**
  make `resolve_data_dir` search both `<exe>/../share/xyzedit` and `<exe>/data` (after
  fixing blocker 1) so both dev and installed layouts work.
- Bundle non-system runtime libs with `install(FILES ...)` or, better,
  `install(CODE)` + BundleUtilities / `fixup_bundle` (mac), or CPack's dependency
  handling. Set per-platform rpath (blocker 4).
- Add CPack generators: `TGZ` (Linux), `DragNDrop`/`Bundle` (macOS `.dmg`/`.app`),
  `ZIP` + optional `NSIS`/`WIX` (Windows).

### 5b. GitHub Actions matrix (`.github/workflows/release.yml`)
- Trigger on `push: tags: ['v*']` (+ `workflow_dispatch` for manual test runs).
- Matrix: `ubuntu-22.04`, `macos-13` (x86_64) + `macos-14` (arm64), `windows-2022`.
- Per job:
  1. checkout; install toolchain (cmake, ninja, platform FLTK deps OR let FetchContent
     build FLTK).
  2. configure + build **Release** (`-DCMAKE_BUILD_TYPE=Release`); default no-RDKit
     portable build (see §3).
  3. **run the test suite** (`ctest --output-on-failure`) — never publish an untested build.
  4. `cpack` → artifact.
  5. **smoke-test the packaged artifact** in a clean step: unpack to a fresh dir with
     no build env and run `./xyzedit-gui --help` / open a bundled `.xyz` headlessly
     (xvfb on Linux) — this catches missing-lib / missing-data regressions the build
     step hides.
  6. `actions/upload-artifact` for CI; `softprops/action-gh-release` to attach to the
     tagged release.
- Keep a separate lightweight `ci.yml` on PRs: Linux build + tests only (fast feedback).

### 5c. Checking / verification (make failure loud)
- **Clean-room smoke test is mandatory** in CI (step 5b.5) — building "works on the
  runner" ≠ "runs on a user machine". Use containers (Linux) and a fresh directory
  (mac/Win) with the build env removed from PATH.
- Add a tiny runtime self-check: on launch, verify `data/fragments` resolved; if not,
  print the searched paths (helps users + CI logs).
- Test the **optional-feature messaging** paths in CI (RDKit-off build: `:smi` says
  disabled; xTB absent: `:o` says install xTB).
- macOS: unsigned binaries get Gatekeeper-quarantined. Decide: document the
  `xattr -dr com.apple.quarantine` workaround, or set up codesign+notarization
  (needs an Apple Developer cert — a real cost/step).
- Windows: confirm no MSVC runtime DLL surprise (ship the redistributable or link
  `/MT` static runtime).

---

## 6. Suggested order of work (checklist)

1. [ ] Explore per §4 (measure deps on a clean container; reproduce the failure).
2. [ ] Fix blocker 1 (portable exe-path in `paths.cpp`) — unblocks install() layout.
3. [ ] Add `install()` + make `resolve_data_dir` find installed + dev layouts; verify
       "copy only the binary, still finds fragments".
4. [ ] Decide §3 (RDKit off by default; FLTK via FetchContent; xTB external).
5. [ ] CMake FetchContent FLTK 1.4 static; drop stale conda-first FLTK comment.
6. [ ] Per-platform rpath/loader (blocker 4); bundle any remaining runtime libs.
7. [ ] CPack generators + a first **local** package on Linux; clean-room smoke test.
8. [ ] `ci.yml` (PR: Linux build+test).
9. [ ] `release.yml` matrix (3 OSes, build+test+cpack+smoke+upload).
10. [ ] Blocker 2 (subprocess abstraction) OR gate `:o` off on Windows for v1.
11. [ ] macOS signing/notarization decision; Windows runtime decision.
12. [ ] Update README build/install section + a short INSTALL for end users.

## 7. Gotchas
- FLTK 1.4 is **not** on old distro/runner images — FetchContent avoids the version lottery.
- RDKit is large and drags in Boost at runtime — the no-RDKit default keeps binaries small.
- `XTB_BINARY_PATH` must **not** bake the build machine's path into a released binary.
- macOS is two arches (x86_64 + arm64) — build both or a universal binary.
- The X11 `xyzedit` is Linux-only by design — don't try to port it; ship `xyzedit-gui`
  everywhere and `xyzedit` on Linux only.
- Always run the **packaged** artifact in a clean env in CI; a passing build step is not proof.
