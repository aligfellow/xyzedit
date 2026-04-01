#include <catch2/catch_test_macros.hpp>

#include "core/math3d.h"
#include "core/molecule.h"
#include "core/selection.h"

using namespace xyzedit;

TEST_CASE("Screen rectangle selection picks projected atom centers") {
    Molecule mol;
    mol.add_atom(6, -1.0, 0.0, 0.0);  // index 0 -> x=90
    mol.add_atom(6, 0.0, 0.0, 0.0);   // index 1 -> x=100
    mol.add_atom(6, 1.0, 0.0, 0.0);   // index 2 -> x=110

    auto picked = pick_atoms_in_screen_rect(
        mol, Mat3::identity(), 10.0,
        0.0, 0.0, 0.0,
        100.0, 100.0,
        85, 90, 105, 110);

    REQUIRE(picked == std::vector<int>{0, 1});
}

TEST_CASE("Screen rectangle selection handles inverted drag corners") {
    Molecule mol;
    mol.add_atom(6, -1.0, 0.0, 0.0);
    mol.add_atom(6, 0.0, 0.0, 0.0);
    mol.add_atom(6, 1.0, 0.0, 0.0);

    auto picked = pick_atoms_in_screen_rect(
        mol, Mat3::identity(), 10.0,
        0.0, 0.0, 0.0,
        100.0, 100.0,
        105, 110, 85, 90);

    REQUIRE(picked == std::vector<int>{0, 1});
}

TEST_CASE("Screen rectangle selection respects active rotation") {
    Molecule mol;
    mol.add_atom(6, 1.0, 0.0, 0.0);   // index 0
    mol.add_atom(6, -1.0, 0.0, 0.0);  // index 1

    auto picked = pick_atoms_in_screen_rect(
        mol, Mat3::rotation_z(3.14159265358979323846), 10.0,
        0.0, 0.0, 0.0,
        100.0, 100.0,
        85, 90, 95, 110);

    REQUIRE(picked == std::vector<int>{0});
}

TEST_CASE("Compact selection formatter collapses runs of 5 or more") {
    Molecule mol;
    for (int i = 0; i < 12; ++i) {
        mol.add_atom(6, static_cast<double>(i), 0.0, 0.0);
    }
    const std::vector<int> sel{0, 1, 2, 3, 4, 7, 8, 9, 10};

    const std::string label = format_selection_compact(mol, sel, 5);
    REQUIRE(label == "0-4,C7,C8,C9,C10");
}

TEST_CASE("Compact selection formatter keeps short runs expanded") {
    Molecule mol;
    for (int i = 0; i < 6; ++i) {
        mol.add_atom(6, static_cast<double>(i), 0.0, 0.0);
    }
    const std::vector<int> sel{0, 1, 2, 3};

    const std::string label = format_selection_compact(mol, sel, 5);
    REQUIRE(label == "C0,C1,C2,C3");
}

TEST_CASE("Compact selection formatter preserves first-seen order and deduplicates") {
    Molecule mol;
    for (int i = 0; i < 14; ++i) {
        mol.add_atom(6, static_cast<double>(i), 0.0, 0.0);
    }
    const std::vector<int> sel{8, 9, 9, 10, 11, 12, 2, 3, 4, 5, 6};

    const std::string label = format_selection_compact(mol, sel, 5);
    REQUIRE(label == "8-12,2-6");
}
