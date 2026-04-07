cmake_minimum_required(VERSION 3.18)
project(xyzedit LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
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
            RDKitSubstructMatch RDKitAlignment)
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

# --- xTB binary (optional, for :opt command) ---
find_program(XTB_BINARY xtb PATHS "$ENV{CONDA_PREFIX}/bin" ENV PATH)
if(XTB_BINARY)
    message(STATUS "xTB: found ${XTB_BINARY}")
    target_compile_definitions(xyzedit_core PUBLIC XTB_BINARY_PATH="${XTB_BINARY}")
else()
    message(STATUS "xTB: not found (will check PATH at runtime)")
endif()

# --- xyzedit (pure X11, lightweight — only if X11 available) ---
find_package(X11 QUIET)
if(X11_FOUND)
    file(GLOB X11_SRC "src/x11/*.cpp")
    list(FILTER X11_SRC EXCLUDE REGEX "main\\.cpp$")
    add_executable(xyzedit src/x11/main.cpp ${X11_SRC})
    target_include_directories(xyzedit PRIVATE src)
    target_link_libraries(xyzedit xyzedit_core ${X11_LIBRARIES})
    set_target_properties(xyzedit PROPERTIES
        BUILD_RPATH "${CMAKE_SOURCE_DIR}/deps/rdkit/lib;/usr/lib;/usr/lib64;/lib64"
        INSTALL_RPATH "$ORIGIN/lib:/usr/lib:/usr/lib64:/lib64"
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
        BUILD_RPATH "${CMAKE_SOURCE_DIR}/deps/rdkit/lib;/usr/lib;/usr/lib64;/lib64"
        INSTALL_RPATH "$ORIGIN/lib:/usr/lib:/usr/lib64:/lib64"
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
