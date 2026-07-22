cmake_minimum_required(VERSION 3.18)
project(xyzedit VERSION 0.4.10 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)  # modern FetchContent timestamps
endif()

# Executables in build/bin/ (matches the installed bin/ layout).
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

# Where installed binaries find their bundled libs (../lib next to bin/).
if(APPLE)
    set(XYZEDIT_INSTALL_RPATH "@loader_path/../lib")
else()
    set(XYZEDIT_INSTALL_RPATH "$ORIGIN/../lib")
endif()

# Applied to our targets only, never the FetchContent FLTK subtree.
set(XYZEDIT_WARNINGS -Wall -Wextra)

# --- RDKit (optional, for SMILES) ---
option(WITH_RDKIT "Build with RDKit for SMILES support" ON)
set(RDKIT_ROOT "" CACHE PATH "RDKit root (auto-detected if empty)")
set(HAS_RDKIT OFF)
if(WITH_RDKIT)
    foreach(_path "$ENV{CONDA_PREFIX}" "/usr/local" "/usr")
        if(EXISTS "${_path}/include/rdkit/GraphMol/GraphMol.h")
            set(RDKIT_ROOT "${_path}")
            break()
        endif()
    endforeach()
    find_path(BOOST_INCLUDE_DIR boost/config.hpp
        PATHS "$ENV{CONDA_PREFIX}/include" "/usr/include" "/usr/local/include")

    if(EXISTS "${RDKIT_ROOT}/include/rdkit/GraphMol/GraphMol.h" AND BOOST_INCLUDE_DIR)
        set(HAS_RDKIT ON)
        # Applied per-target below, not via global include_directories(): a global
        # include leaks the env include dir into FLTK's exported interface, and
        # when the env lives in-source (./.pixi) CMake rejects it.
        set(RDKIT_INCLUDE_DIRS "${RDKIT_ROOT}/include/rdkit" "${BOOST_INCLUDE_DIR}")
        # Link by absolute path, not link_directories()+-lFoo: a global -L on the
        # env lib dir makes ld pull the env's newer glib to satisfy the system
        # Pango stack and break the link on older distros. find_library gives the
        # right suffix per platform; RDKit's own boost deps resolve via its RUNPATH.
        set(RDKIT_LIBS "")
        foreach(_rk
            RDKitSmilesParse RDKitGraphMol RDKitFileParsers
            RDKitDistGeomHelpers RDKitDistGeometry
            RDKitForceField RDKitForceFieldHelpers
            RDKitRDGeneral RDKitRDGeometryLib
            RDKitEigenSolvers RDKitMolTransforms
            RDKitSubstructMatch RDKitAlignment
            RDKitDetermineBonds)
            find_library(RDKLIB_${_rk} NAMES ${_rk} PATHS "${RDKIT_ROOT}/lib" NO_DEFAULT_PATH)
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
# std::thread needs libpthread linked explicitly on older glibc (<2.34), where
# pthread isn't yet merged into libc. No-op on newer systems.
find_package(Threads REQUIRED)
target_link_libraries(xyzedit_core Threads::Threads)
# Conda's RDKit needs a newer libstdc++ than an old system ships. Link the env's
# libstdc++ (which we also bundle) so its symbols satisfy RDKit's .so's at link
# time instead of the older system one. Linux only; no-op elsewhere.
if(UNIX AND NOT APPLE AND RDKIT_ROOT)
    find_library(ENV_STDCXX NAMES stdc++ PATHS "${RDKIT_ROOT}/lib" NO_DEFAULT_PATH)
    if(ENV_STDCXX)
        target_link_libraries(xyzedit_core ${ENV_STDCXX})
    endif()
endif()
if(HAS_RDKIT)
    target_compile_definitions(xyzedit_core PUBLIC HAS_RDKIT=1)
    target_include_directories(xyzedit_core SYSTEM PRIVATE ${RDKIT_INCLUDE_DIRS})
    target_link_libraries(xyzedit_core ${RDKIT_LIBS})
endif()

# xTB (for :o) is a subprocess resolved from PATH at runtime — not linked.
message(STATUS "xTB: resolved from PATH at runtime")

# --- xyzedit-x11 (pure X11, Linux only) ---
# Only search for X11 on Linux; macOS ships /opt/X11 and would wrongly enable it.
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
        INSTALL_RPATH "${XYZEDIT_INSTALL_RPATH}")
    message(STATUS "X11 binary (xyzedit-x11): enabled")
else()
    message(STATUS "X11 binary: disabled")
endif()

# --- xyzedit (FLTK GUI, primary frontend) ---
# FLTK >= 1.4 is built from source (pinned, static) by default; conda-forge has
# no 1.4. Pass -DFLTK_LIB=<path> to use a prebuilt FLTK instead.
option(WITH_FLTK "Build FLTK GUI version" ON)
option(FLTK_FROM_SOURCE "Build FLTK 1.4 from source via FetchContent" ON)
set(FLTK_OK OFF)
set(FLTK_IMPORTED "")  # fltk::fltk when built from source
if(WITH_FLTK)
    if(FLTK_FROM_SOURCE AND NOT FLTK_LIB)
        include(FetchContent)
        set(FLTK_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
        set(FLTK_BUILD_TEST        OFF CACHE BOOL "" FORCE)
        set(FLTK_BUILD_EXAMPLES    OFF CACHE BOOL "" FORCE)
        set(FLTK_BUILD_FLUID       OFF CACHE BOOL "" FORCE)
        set(FLTK_BUILD_FLTK_OPTIONS OFF CACHE BOOL "" FORCE)
        set(FLTK_BUILD_FORMS       OFF CACHE BOOL "" FORCE)
        set(FLTK_BUILD_GL          OFF CACHE BOOL "" FORCE)
        # Backend/rendering options are Linux-only (macOS→Cocoa, Windows→GDI auto).
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            set(FLTK_BACKEND_WAYLAND OFF CACHE BOOL "" FORCE)
            set(FLTK_BACKEND_X       ON  CACHE BOOL "" FORCE)
            set(FLTK_USE_PANGO       ON  CACHE BOOL "" FORCE)
            set(FLTK_GRAPHICS_CAIRO  ON  CACHE BOOL "" FORCE)
        endif()
        FetchContent_Declare(fltk
            URL https://github.com/fltk/fltk/releases/download/release-1.4.5/fltk-1.4.5-source.tar.gz
            URL_HASH SHA256=eede1fb2b8e9c2e581e77082e15252145855c79aad30070ee3b24aabe2f926f1
            EXCLUDE_FROM_ALL)  # static-linked; keep FLTK's install rules out of our package
        message(STATUS "FLTK: building 1.4.5 from source (static)")
        FetchContent_MakeAvailable(fltk)
        # On old systems FLTK links the env's cairo/glib and puts the in-source
        # env include (./.pixi/...) in its interface, which CMake rejects. We only
        # use FL/*.H, so drop those paths. No-op when FLTK used system libs.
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
            message(WARNING "FLTK: source build did not produce fltk::fltk")
        endif()
    else()
        # Prebuilt/system FLTK (direct find avoids broken cluster CONFIG files).
        if(NOT FLTK_INCLUDE_DIR)
            find_path(FLTK_INCLUDE_DIR FL/Fl.H PATHS /usr/include /usr/local/include)
        endif()
        if(FLTK_INCLUDE_DIR AND FLTK_LIB)
            set(FLTK_OK ON)
            message(STATUS "FLTK: using ${FLTK_LIB}")
        else()
            message(STATUS "FLTK GUI: disabled (set FLTK_LIB or FLTK_FROM_SOURCE=ON)")
        endif()
    endif()
endif()

if(FLTK_OK)
    file(GLOB UI_SRC "src/gui/*.cpp")
    add_executable(xyzedit ${UI_SRC} src/main.cpp)
    target_include_directories(xyzedit PRIVATE src)

    if(FLTK_IMPORTED)
        target_link_libraries(xyzedit xyzedit_core ${FLTK_IMPORTED})
    else()
        target_include_directories(xyzedit SYSTEM PRIVATE ${FLTK_INCLUDE_DIR})
        target_link_libraries(xyzedit xyzedit_core ${FLTK_LIB})
        find_library(PCRE2_LIB pcre2-8 PATHS /usr/lib /usr/lib64 NO_DEFAULT_PATH)
        if(PCRE2_LIB)
            target_link_libraries(xyzedit ${PCRE2_LIB})
        endif()
    endif()

    # Raw-X11 viewport fast path for SSH (mol_viewport.cpp): needs cairo-xlib.h
    # to reach the back-buffer drawable behind FLTK's cairo context. Header-only —
    # the cairo/X11 libs already come in through static FLTK.
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND FLTK_IMPORTED)
        find_package(PkgConfig QUIET)
        if(PkgConfig_FOUND)
            pkg_check_modules(CAIRO_XLIB cairo x11)
        endif()
        if(CAIRO_XLIB_FOUND)
            target_compile_definitions(xyzedit PRIVATE XYZEDIT_CAIRO_XLIB=1)
            target_include_directories(xyzedit SYSTEM PRIVATE ${CAIRO_XLIB_INCLUDE_DIRS})
        else()
            message(STATUS "cairo/x11 headers not found: remote_render fast path disabled")
        endif()
    endif()

    # Link the SYSTEM libgio explicitly: because we link RDKit from the env lib
    # dir, ld would otherwise satisfy the Pango stack's indirect libgio from the
    # env's newer glib and break the link on older glibc.
    if(UNIX AND NOT APPLE)
        find_library(SYS_GIO NAMES gio-2.0 PATHS /usr/lib/x86_64-linux-gnu /usr/lib /usr/lib64 NO_DEFAULT_PATH)
        if(SYS_GIO)
            target_link_libraries(xyzedit ${SYS_GIO})
        endif()
    endif()

    set_target_properties(xyzedit PROPERTIES
        BUILD_RPATH "${RDKIT_ROOT}/lib"
        INSTALL_RPATH "${XYZEDIT_INSTALL_RPATH}")
    message(STATUS "FLTK GUI (xyzedit): enabled")
else()
    message(STATUS "FLTK GUI: disabled")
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

foreach(_t xyzedit_core xyzedit xyzedit-x11 xyzedit_tests)
    if(TARGET ${_t})
        target_compile_options(${_t} PRIVATE ${XYZEDIT_WARNINGS})
    endif()
endforeach()

# --- Install + package ---
# Layout: bin/{xyzedit, xyzedit-x11}, lib/ (bundled RDKit/Boost), share/xyzedit/fragments.
if(TARGET xyzedit)
    install(TARGETS xyzedit RUNTIME DESTINATION bin)
endif()
if(TARGET xyzedit-x11)
    install(TARGETS xyzedit-x11 RUNTIME DESTINATION bin)
endif()
install(DIRECTORY data/fragments DESTINATION share/xyzedit)

# Copy the non-system runtime libs next to the binary (runs without conda).
if(UNIX AND NOT APPLE AND FLTK_OK)
    # Linux: ldd-driven allowlist copy into lib/.
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/cmake/bundle_linux_libs.cmake.in"
                   "${CMAKE_CURRENT_BINARY_DIR}/bundle_linux_libs.cmake" @ONLY)
    install(SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/bundle_linux_libs.cmake")
elseif(APPLE AND FLTK_OK)
    # macOS: dylibbundler copies the dylib closure into lib/ and rewrites load
    # commands to @loader_path/../lib. -s points it at the env (RDKit dylibs use
    # @rpath names); without it it prompts interactively and hangs CI, so the
    # INPUT_FILE/TIMEOUT are hard backstops. Needs `brew install dylibbundler`.
    install(CODE "
        message(STATUS \"Bundling macOS dylibs (dylibbundler)\")
        execute_process(
            COMMAND dylibbundler -od -b
                    -x \"\${CMAKE_INSTALL_PREFIX}/bin/xyzedit\"
                    -d \"\${CMAKE_INSTALL_PREFIX}/lib\"
                    -p \"@loader_path/../lib\"
                    -s \"${RDKIT_ROOT}/lib\"
            INPUT_FILE /dev/null TIMEOUT 600 RESULT_VARIABLE _db_rc)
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
set(CPACK_GENERATOR "TXZ")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Terminal/GUI XYZ molecular structure editor")
include(CPack)
