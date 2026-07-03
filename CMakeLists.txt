cmake_minimum_required(VERSION 3.18)
project(xyzedit VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Use the modern FetchContent timestamp behavior (silences the CMP0135 warning).
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

# Classic layout: executables in build/bin/ (matches the installed bin/ layout).
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

# Installed binaries load their bundled libs from ../lib next to bin/.
if(APPLE)
    set(XYZEDIT_INSTALL_RPATH "@loader_path/../lib")
else()
    set(XYZEDIT_INSTALL_RPATH "$ORIGIN/../lib")
endif()

# Our warning flags apply to OUR targets only (see xyzedit_warnings below), not
# to the FetchContent FLTK subtree — otherwise the build drowns in FLTK's own
# -Wextra warnings, which we neither own nor can fix.
set(XYZEDIT_WARNINGS -Wall -Wextra)

# --- RDKit (optional) ---
option(WITH_RDKIT "Build with RDKit for SMILES support" ON)
set(RDKIT_ROOT "" CACHE PATH "RDKit root (auto-detected if empty)")

# Auto-detect RDKit from common locations
set(HAS_RDKIT OFF)
if(WITH_RDKIT)
    # Search for RDKit: conda env, system paths
    set(_SEARCH_PATHS "$ENV{CONDA_PREFIX}" "/usr/local" "/usr")
    foreach(_path ${_SEARCH_PATHS})
        if(EXISTS "${_path}/include/rdkit/GraphMol/GraphMol.h")
            set(RDKIT_ROOT "${_path}")
            break()
        endif()
    endforeach()

    # Boost headers
    find_path(BOOST_INCLUDE_DIR boost/config.hpp
        PATHS "$ENV{CONDA_PREFIX}/include" "/usr/include" "/usr/local/include")

    if(EXISTS "${RDKIT_ROOT}/include/rdkit/GraphMol/GraphMol.h" AND BOOST_INCLUDE_DIR)
        set(HAS_RDKIT ON)
        # NB: applied per-target (xyzedit_core) below, NOT via global
        # include_directories() — a global include would leak the conda/pixi
        # include dir into the FetchContent FLTK subtree, and since that dir sits
        # inside the source tree (./.pixi) CMake rejects it in FLTK's exported
        # interface ("prefixed in the source directory") — breaking the build.
        set(RDKIT_INCLUDE_DIRS "${RDKIT_ROOT}/include/rdkit" "${BOOST_INCLUDE_DIR}")
        # Link RDKit by absolute path (NOT link_directories + -lFoo): a global
        # -L${RDKIT_ROOT}/lib would put the conda/pixi lib dir on the linker's
        # search path and pull its newer glib/gio to satisfy the *system* Pango
        # stack's indirect deps — breaking the link on older distros. Full paths
        # confine pixi to exactly these libs; RDKit's own boost deps resolve via
        # the RDKit libs' embedded $ORIGIN RUNPATH.
        # find_library resolves the right suffix per platform (.so/.dylib/.dll).
        set(RDKIT_LIBS "")
        foreach(_rk
            RDKitSmilesParse RDKitGraphMol RDKitFileParsers
            RDKitDistGeomHelpers RDKitDistGeometry
            RDKitForceField RDKitForceFieldHelpers
            RDKitRDGeneral RDKitRDGeometryLib
            RDKitEigenSolvers RDKitMolTransforms
            RDKitSubstructMatch RDKitAlignment
            RDKitDetermineBonds)
            find_library(RDKLIB_${_rk} NAMES ${_rk}
                PATHS "${RDKIT_ROOT}/lib" NO_DEFAULT_PATH)
            if(RDKLIB_${_rk})
                list(APPEND RDKIT_LIBS "${RDKLIB_${_rk}}")
            else()
                message(FATAL_ERROR "RDKit library not found: ${_rk} in ${RDKIT_ROOT}/lib")
            endif()
        endforeach()
        message(STATUS "RDKit: FOUND (${RDKIT_ROOT})")
    else()
        message(STATUS "RDKit: NOT FOUND (SMILES disabled, XYZ fragments still work)")
    endif()
endif()

# --- Core library ---
file(GLOB CORE_SRC "src/core/*.cpp")
if(NOT HAS_RDKIT)
    list(FILTER CORE_SRC EXCLUDE REGEX "smiles\\.cpp$")
endif()
add_library(xyzedit_core STATIC ${CORE_SRC})
target_include_directories(xyzedit_core PUBLIC src)
if(HAS_RDKIT)
    target_compile_definitions(xyzedit_core PUBLIC HAS_RDKIT=1)
    target_include_directories(xyzedit_core SYSTEM PRIVATE ${RDKIT_INCLUDE_DIRS})
    target_link_libraries(xyzedit_core ${RDKIT_LIBS})
endif()

# --- xTB (runtime dependency, for the :o command) ---
# xTB is launched as a subprocess and resolved from PATH at runtime
# (find_on_path in optimizer.cpp). No path is baked into the binary, so release
# builds stay portable. Install a g-xtb build of xtb and put it on PATH.
message(STATUS "xTB: resolved from PATH at runtime (not linked, not baked in)")

# --- xyzedit-x11 (pure X11, lightweight — Linux only by design) ---
# Only look for X11 on Linux: macOS runners ship /opt/X11 so find_package would
# otherwise succeed and try to build this Linux-only frontend.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(X11 QUIET)
endif()
if(X11_FOUND)
    file(GLOB X11_SRC "src/x11/*.cpp")
    list(FILTER X11_SRC EXCLUDE REGEX "main\\.cpp$")
    add_executable(xyzedit-x11 src/x11/main.cpp ${X11_SRC})
    target_include_directories(xyzedit-x11 PRIVATE src ${X11_INCLUDE_DIR})
    target_link_libraries(xyzedit-x11 xyzedit_core ${X11_LIBRARIES})
    set_target_properties(xyzedit-x11 PROPERTIES
        BUILD_RPATH "${RDKIT_ROOT}/lib"
        INSTALL_RPATH "${XYZEDIT_INSTALL_RPATH}"
    )
    message(STATUS "X11 binary (xyzedit-x11): enabled")
else()
    message(STATUS "X11 binary: disabled (X11 not found)")
endif()

# --- xyzedit (FLTK GUI, primary frontend) ---
# Two ways to get FLTK >= 1.4 (needed for anti-aliased Cairo/Pango rendering):
#   1. FLTK_FROM_SOURCE=ON (default): FetchContent builds a pinned FLTK 1.4.x
#      static — reproducible, no system dependency, links into the binary.
#   2. Pass -DFLTK_LIB=<path> (and optionally -DFLTK_INCLUDE_DIR): use that
#      system/prebuilt FLTK instead (override; disables the source build).
option(WITH_FLTK "Build FLTK GUI version" ON)
option(FLTK_FROM_SOURCE "Build FLTK 1.4 from source via FetchContent" ON)
set(FLTK_OK OFF)
set(FLTK_IMPORTED "")  # set to fltk::fltk when built from source
if(WITH_FLTK)
    if(FLTK_FROM_SOURCE AND NOT FLTK_LIB)
        include(FetchContent)
        # Trim FLTK to what we ship: static lib, no GL (app renders in software),
        # no fluid/tests/examples/forms. Common to all platforms.
        set(FLTK_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
        set(FLTK_BUILD_TEST        OFF CACHE BOOL "" FORCE)
        set(FLTK_BUILD_EXAMPLES    OFF CACHE BOOL "" FORCE)
        set(FLTK_BUILD_FLUID       OFF CACHE BOOL "" FORCE)
        set(FLTK_BUILD_FLTK_OPTIONS OFF CACHE BOOL "" FORCE)
        set(FLTK_BUILD_FORMS       OFF CACHE BOOL "" FORCE)
        set(FLTK_BUILD_GL          OFF CACHE BOOL "" FORCE)
        # Backend/rendering options are Linux-only; macOS uses Cocoa (Quartz) and
        # Windows uses GDI+ automatically — leave FLTK to auto-detect there.
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            set(FLTK_BACKEND_WAYLAND OFF CACHE BOOL "" FORCE)  # X11 only, matches app
            set(FLTK_BACKEND_X       ON  CACHE BOOL "" FORCE)
            set(FLTK_USE_PANGO       ON  CACHE BOOL "" FORCE)  # anti-aliased text
            set(FLTK_GRAPHICS_CAIRO  ON  CACHE BOOL "" FORCE)
        endif()
        FetchContent_Declare(fltk
            URL https://github.com/fltk/fltk/releases/download/release-1.4.5/fltk-1.4.5-source.tar.gz
            URL_HASH SHA256=eede1fb2b8e9c2e581e77082e15252145855c79aad30070ee3b24aabe2f926f1
            EXCLUDE_FROM_ALL  # we static-link FLTK; keep its install rules out of our package
        )
        message(STATUS "FLTK: building 1.4.5 from source (static)")
        FetchContent_MakeAvailable(fltk)
        # On old systems FLTK links conda/pixi's cairo/glib and adds their include
        # dir (…/.pixi/…/include) to its PUBLIC interface. Since .pixi lives inside
        # the source tree, CMake then aborts ("prefixed in the source directory").
        # We only compile against FL/*.H (not cairo/glib), so drop those .pixi
        # entries from FLTK's exported include dirs. No-op when FLTK used system libs.
        if(TARGET fltk)
            get_target_property(_fltk_inc fltk INTERFACE_INCLUDE_DIRECTORIES)
            if(_fltk_inc)
                list(FILTER _fltk_inc EXCLUDE REGEX "\\.pixi")
                set_target_properties(fltk PROPERTIES INTERFACE_INCLUDE_DIRECTORIES "${_fltk_inc}")
            endif()
        endif()
        if(TARGET fltk::fltk)
            set(FLTK_OK ON)
            set(FLTK_IMPORTED fltk::fltk)
        else()
            message(WARNING "FLTK: source build did not produce fltk::fltk target")
        endif()
    else()
        # Override path: locate a prebuilt/system FLTK. Direct find (no CONFIG)
        # avoids broken cluster CONFIG files (e.g. missing fluid → hard error).
        if(NOT FLTK_INCLUDE_DIR)
            find_path(FLTK_INCLUDE_DIR FL/Fl.H PATHS /usr/include /usr/local/include)
        endif()
        if(FLTK_INCLUDE_DIR AND FLTK_LIB)
            set(FLTK_OK ON)
            message(STATUS "FLTK: using ${FLTK_LIB}")
        else()
            message(STATUS "FLTK GUI: disabled (FLTK not found; set FLTK_LIB or FLTK_FROM_SOURCE=ON)")
        endif()
    endif()
endif()

if(FLTK_OK)
    file(GLOB UI_SRC "src/gui/*.cpp")
    add_executable(xyzedit ${UI_SRC} src/main.cpp)
    target_include_directories(xyzedit PRIVATE src)

    if(FLTK_IMPORTED)
        # Source build: fltk::fltk carries its own include dirs + transitive
        # link deps (system pango/cairo/X11/fontconfig, an internal PCRE).
        target_link_libraries(xyzedit xyzedit_core ${FLTK_IMPORTED})
    else()
        target_include_directories(xyzedit SYSTEM PRIVATE ${FLTK_INCLUDE_DIR})
        target_link_libraries(xyzedit xyzedit_core ${FLTK_LIB})
        find_library(PCRE2_LIB pcre2-8 PATHS /usr/lib /usr/lib64 NO_DEFAULT_PATH)
        if(PCRE2_LIB)
            target_link_libraries(xyzedit ${PCRE2_LIB})
        endif()
    endif()

    # FLTK's Pango stack needs libgio indirectly. Because we link RDKit from the
    # pixi/conda lib dir, that dir is on the linker's implicit search path, and
    # ld would otherwise satisfy this indirect libgio from the env's *newer* glib
    # — breaking the link where the system glib is older. Link the SYSTEM libgio
    # explicitly (system dirs only) so ld resolves it directly and never looks in
    # the env. Harmless where glib versions already match.
    if(UNIX AND NOT APPLE)
        find_library(SYS_GIO NAMES gio-2.0
            PATHS /usr/lib/x86_64-linux-gnu /usr/lib /usr/lib64 NO_DEFAULT_PATH)
        if(SYS_GIO)
            target_link_libraries(xyzedit ${SYS_GIO})
        endif()
    endif()

    set_target_properties(xyzedit PROPERTIES
        BUILD_RPATH "${RDKIT_ROOT}/lib"
        INSTALL_RPATH "${XYZEDIT_INSTALL_RPATH}"
    )
    message(STATUS "FLTK GUI (xyzedit): enabled")
else()
    message(STATUS "FLTK GUI: disabled (FLTK not found)")
endif()

# --- Tests ---
enable_testing()
find_package(Catch2 3 QUIET)
if(NOT Catch2_FOUND)
    find_package(Catch2 QUIET)
endif()

if(Catch2_FOUND)
    file(GLOB TEST_SRC "tests/*.cpp")
    if(NOT HAS_RDKIT)
        list(FILTER TEST_SRC EXCLUDE REGEX "test_fragments\\.cpp$")
    endif()
    add_executable(xyzedit_tests ${TEST_SRC})
    target_include_directories(xyzedit_tests PRIVATE src)
    target_link_libraries(xyzedit_tests xyzedit_core Catch2::Catch2WithMain)
    add_test(NAME xyzedit_tests COMMAND xyzedit_tests)
endif()

# Enable our warning flags on our own targets only (keeps FLTK's build quiet).
foreach(_t xyzedit_core xyzedit xyzedit-x11 xyzedit_tests)
    if(TARGET ${_t})
        target_compile_options(${_t} PRIVATE ${XYZEDIT_WARNINGS})
    endif()
endforeach()

# --- Install + packaging (portable tarball) ---
# Layout: <prefix>/bin/{xyzedit, xyzedit-x11}, <prefix>/lib/*.so (bundled),
#         <prefix>/share/xyzedit/fragments/*.xyz.
# xyzedit is the FLTK GUI (primary frontend); xyzedit-x11 is the Linux-only X11
# build. resolve_data_dir() finds fragments via <exe>/../share/xyzedit/fragments
# and the binaries carry INSTALL_RPATH $ORIGIN/../lib to load the bundled libs.
if(TARGET xyzedit)
    install(TARGETS xyzedit RUNTIME DESTINATION bin)
endif()
if(TARGET xyzedit-x11)
    install(TARGETS xyzedit-x11 RUNTIME DESTINATION bin)
endif()
install(DIRECTORY data/fragments DESTINATION share/xyzedit)

# Copy the non-system runtime libs (RDKit/Boost/...) next to the binary so the
# package runs without conda.
if(UNIX AND NOT APPLE AND FLTK_OK)
    # Linux: ldd-driven allowlist copy into lib/ (binaries carry $ORIGIN/../lib).
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/cmake/bundle_linux_libs.cmake.in"
                   "${CMAKE_CURRENT_BINARY_DIR}/bundle_linux_libs.cmake" @ONLY)
    install(SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/bundle_linux_libs.cmake")
elseif(APPLE AND FLTK_OK)
    # macOS: dylibbundler copies the non-system dylib closure into lib/ and
    # rewrites load commands to @loader_path/../lib (ignores /usr/lib + /System
    # frameworks by default). Requires `brew install dylibbundler`.
    #   -s <dir>  : the RDKit dylibs' install names are @rpath/…; point
    #               dylibbundler at the env lib dir or it can't resolve them and
    #               drops into an interactive prompt that hangs in CI.
    #   INPUT_FILE/TIMEOUT : hard backstops so it can never block a runner.
    install(CODE "
        message(STATUS \"Bundling macOS dylibs (dylibbundler)\")
        execute_process(
            COMMAND dylibbundler -od -b
                    -x \"\${CMAKE_INSTALL_PREFIX}/bin/xyzedit\"
                    -d \"\${CMAKE_INSTALL_PREFIX}/lib\"
                    -p \"@loader_path/../lib\"
                    -s \"${RDKIT_ROOT}/lib\"
            INPUT_FILE /dev/null
            TIMEOUT 600
            RESULT_VARIABLE _db_rc)
        if(NOT _db_rc EQUAL 0)
            message(FATAL_ERROR \"dylibbundler failed or timed out (rc=\${_db_rc})\")
        endif()
    ")
endif()

set(CPACK_PACKAGE_NAME "xyzedit")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
if(APPLE)
    set(CPACK_PACKAGE_FILE_NAME "xyzedit-${PROJECT_VERSION}-macos-${CMAKE_SYSTEM_PROCESSOR}")
else()
    set(CPACK_PACKAGE_FILE_NAME "xyzedit-${PROJECT_VERSION}-linux-x86_64")
endif()
set(CPACK_GENERATOR "TXZ")   # .tar.xz — ~30% smaller than gzip for this payload
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Terminal/GUI XYZ molecular structure editor")
include(CPack)
