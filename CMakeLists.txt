cmake_minimum_required(VERSION 3.18)
project(xyzedit VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_compile_options(-Wall -Wextra)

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
        include_directories("${RDKIT_ROOT}/include/rdkit")
        include_directories("${BOOST_INCLUDE_DIR}")
        link_directories("${RDKIT_ROOT}/lib")
        set(RDKIT_LIBS
            RDKitSmilesParse RDKitGraphMol RDKitFileParsers
            RDKitDistGeomHelpers RDKitDistGeometry
            RDKitForceField RDKitForceFieldHelpers
            RDKitRDGeneral RDKitRDGeometryLib
            RDKitEigenSolvers RDKitMolTransforms
            RDKitSubstructMatch RDKitAlignment
            RDKitDetermineBonds)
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
    target_link_libraries(xyzedit_core ${RDKIT_LIBS})
endif()

# --- xTB (runtime dependency, for the :o command) ---
# xTB is launched as a subprocess and resolved from PATH at runtime
# (find_on_path in optimizer.cpp). No path is baked into the binary, so release
# builds stay portable. Install a g-xtb build of xtb and put it on PATH.
message(STATUS "xTB: resolved from PATH at runtime (not linked, not baked in)")

# --- xyzedit (pure X11, lightweight — only if X11 available) ---
find_package(X11 QUIET)
if(X11_FOUND)
    file(GLOB X11_SRC "src/x11/*.cpp")
    list(FILTER X11_SRC EXCLUDE REGEX "main\\.cpp$")
    add_executable(xyzedit src/x11/main.cpp ${X11_SRC})
    target_include_directories(xyzedit PRIVATE src ${X11_INCLUDE_DIR})
    target_link_libraries(xyzedit xyzedit_core ${X11_LIBRARIES})
    set_target_properties(xyzedit PROPERTIES
        BUILD_RPATH "${RDKIT_ROOT}/lib"
        INSTALL_RPATH "$ORIGIN/../lib"
    )
    message(STATUS "X11 binary: enabled")
else()
    message(STATUS "X11 binary: disabled (X11 not found)")
endif()

# --- xyzedit-gui (optional: FLTK GUI) ---
option(WITH_FLTK "Build FLTK GUI version" ON)
set(FLTK_OK OFF)
if(WITH_FLTK)
    # Try to find FLTK headers and library directly — avoids broken CONFIG
    # files on clusters (e.g., missing fluid binary causes hard cmake error)
    # Prefer conda FLTK (1.4) over system FLTK (may be 1.3)
    find_path(FLTK_INCLUDE_DIR FL/Fl.H
        PATHS "$ENV{CONDA_PREFIX}/include" NO_DEFAULT_PATH)
    find_library(FLTK_LIB fltk
        PATHS "$ENV{CONDA_PREFIX}/lib" NO_DEFAULT_PATH)
    if(NOT FLTK_INCLUDE_DIR)
        find_path(FLTK_INCLUDE_DIR FL/Fl.H
            PATHS /usr/include /usr/local/include)
    endif()
    if(NOT FLTK_LIB)
        find_library(FLTK_LIB fltk
            PATHS /usr/lib /usr/lib64 /usr/local/lib)
    endif()
    if(FLTK_INCLUDE_DIR AND FLTK_LIB)
        set(FLTK_OK ON)
        message(STATUS "FLTK: found ${FLTK_LIB}")
    else()
        message(STATUS "FLTK GUI: disabled (FLTK not found)")
    endif()
endif()

if(FLTK_OK)
    file(GLOB UI_SRC "src/gui/*.cpp")
    add_executable(xyzedit-gui ${UI_SRC} src/main.cpp)
    target_include_directories(xyzedit-gui PRIVATE src)

    target_include_directories(xyzedit-gui SYSTEM PRIVATE ${FLTK_INCLUDE_DIR})
    target_link_libraries(xyzedit-gui xyzedit_core ${FLTK_LIB})

    find_library(PCRE2_LIB pcre2-8 PATHS /usr/lib /usr/lib64 NO_DEFAULT_PATH)
    if(PCRE2_LIB)
        target_link_libraries(xyzedit-gui ${PCRE2_LIB})
    endif()

    set_target_properties(xyzedit-gui PROPERTIES
        BUILD_RPATH "${RDKIT_ROOT}/lib"
        INSTALL_RPATH "$ORIGIN/../lib"
    )
    message(STATUS "FLTK GUI: enabled (xyzedit-gui)")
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

# --- Install + packaging (portable tarball) ---
# Layout: <prefix>/bin/xyzedit[-gui], <prefix>/lib/*.so (bundled),
#         <prefix>/share/xyzedit/fragments/*.xyz.
# resolve_data_dir() finds fragments via <exe>/../share/xyzedit/fragments and
# the binaries carry INSTALL_RPATH $ORIGIN/../lib to load the bundled libs.
if(FLTK_OK)
    install(TARGETS xyzedit-gui RUNTIME DESTINATION bin)
endif()
if(TARGET xyzedit)
    install(TARGETS xyzedit RUNTIME DESTINATION bin)
endif()
install(DIRECTORY data/fragments DESTINATION share/xyzedit)

# Copy the non-system runtime libs (RDKit/Boost/FLTK/...) next to the binary so
# the package runs without conda. Linux only for now (macOS/Windows later).
if(UNIX AND NOT APPLE AND FLTK_OK)
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/cmake/bundle_linux_libs.cmake.in"
                   "${CMAKE_CURRENT_BINARY_DIR}/bundle_linux_libs.cmake" @ONLY)
    install(SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/bundle_linux_libs.cmake")
endif()

set(CPACK_PACKAGE_NAME "xyzedit")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_FILE_NAME "xyzedit-${PROJECT_VERSION}-linux-x86_64")
set(CPACK_GENERATOR "TGZ")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Terminal/GUI XYZ molecular structure editor")
include(CPack)
