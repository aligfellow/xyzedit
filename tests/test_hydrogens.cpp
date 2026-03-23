#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>

#include "core/hydrogens.h"

using namespace xyzedit;
using Catch::Matchers::WithinAbs;

TEST_CASE("addH default adds 1 H per call") {
    Molecule mol;
    mol.add_atom(6, 0, 0, 0);

    int added = add_hydrogens_geom(mol, {0});
    REQUIRE(added == 1);
    REQUIRE(mol.size() == 2);
    REQUIRE(mol.has_bond(0, 1));
}

TEST_CASE("addH with count=4 gives tetrahedral") {
    Molecule mol;
    mol.add_atom(6, 0, 0, 0);

    int added = add_hydrogens_geom(mol, {0}, 4);
    REQUIRE(added == 4);
    REQUIRE(mol.size() == 5);

    for (int i = 1; i < 5; ++i) {
        REQUIRE(mol.has_bond(0, i));
    }

    for (int i = 1; i < 5; ++i) {
        REQUIRE_THAT(mol.distance(0, i), WithinAbs(1.09, 0.1));
    }
}

TEST_CASE("addH to carbon with 1 bond — 3 H tetrahedral (count=3)") {
    Molecule mol;
    mol.add_atom(6, 0, 0, 0);
    mol.add_atom(6, 1.54, 0, 0);
    mol.add_bond(0, 1);

    int added = add_hydrogens_geom(mol, {0}, 3);
    REQUIRE(added == 3);
    REQUIRE(mol.size() == 5);

    // Each H-C-C angle should be ~109.5 deg
    for (int i = 2; i < 5; ++i) {
        double ang = mol.angle(i, 0, 1);
        REQUIRE_THAT(ang, WithinAbs(109.47, 5.0));
    }

    // H-C-H angles should also be ~109.5 deg
    REQUIRE_THAT(mol.angle(2, 0, 3), WithinAbs(109.47, 5.0));
    REQUIRE_THAT(mol.angle(2, 0, 4), WithinAbs(109.47, 5.0));
    REQUIRE_THAT(mol.angle(3, 0, 4), WithinAbs(109.47, 5.0));
}

TEST_CASE("addH to carbon with 1 bond — 2 H gives trigonal planar") {
    Molecule mol;
    mol.add_atom(6, 0, 0, 0);
    mol.add_atom(6, 1.54, 0, 0);
    mol.add_bond(0, 1);

    // Force add exactly 2 H: total coord = 3 → trigonal planar (120°)
    int added = add_hydrogens_geom(mol, {0}, 2);
    REQUIRE(added == 2);
    REQUIRE(mol.size() == 4);

    // All angles should be ~120° (trigonal planar)
    REQUIRE_THAT(mol.angle(2, 0, 1), WithinAbs(120.0, 5.0));
    REQUIRE_THAT(mol.angle(3, 0, 1), WithinAbs(120.0, 5.0));
    REQUIRE_THAT(mol.angle(2, 0, 3), WithinAbs(120.0, 5.0));
}

TEST_CASE("addH default adds 1 H regardless of existing bonds") {
    Molecule mol;
    mol.add_atom(6, 0, 0, 0);
    mol.add_atom(6, 1.54, 0, 0);
    mol.add_atom(6, -0.77, 1.33, 0);
    mol.add_bond(0, 1);
    mol.add_bond(0, 2);

    int added = add_hydrogens_geom(mol, {0});
    REQUIRE(added == 1);  // always 1 per click
    REQUIRE(mol.size() == 4);
}

TEST_CASE("addH to carbon with 3 bonds adds 1") {
    Molecule mol;
    mol.add_atom(6, 0, 0, 0);
    mol.add_atom(6, 1.54, 0, 0);
    mol.add_atom(6, -0.77, 1.33, 0);
    mol.add_atom(6, -0.77, -1.33, 0);
    mol.add_bond(0, 1);
    mol.add_bond(0, 2);
    mol.add_bond(0, 3);

    int added = add_hydrogens_geom(mol, {0});
    REQUIRE(added == 1);
    REQUIRE(mol.size() == 5);
}

TEST_CASE("addH to oxygen with 1 bond — 1 H at 0.96 A") {
    Molecule mol;
    mol.add_atom(8, 0, 0, 0);
    mol.add_atom(6, 1.43, 0, 0);
    mol.add_bond(0, 1);

    int added = add_hydrogens_geom(mol, {0});
    REQUIRE(added == 1);
    REQUIRE(mol.size() == 3);
    REQUIRE_THAT(mol.distance(0, 2), WithinAbs(0.96, 0.1));
}

TEST_CASE("addH on saturated atom still adds 1 (no valence cap)") {
    Molecule mol;
    mol.add_atom(6, 0, 0, 0);
    mol.add_atom(6, 1.54, 0, 0);
    mol.add_atom(6, -1.54, 0, 0);
    mol.add_atom(6, 0, 1.54, 0);
    mol.add_atom(6, 0, -1.54, 0);
    mol.add_bond(0, 1);
    mol.add_bond(0, 2);
    mol.add_bond(0, 3);
    mol.add_bond(0, 4);

    // No valence cap — adds 1 H (hypervalent, user's choice)
    int added = add_hydrogens_geom(mol, {0});
    REQUIRE(added == 1);
    REQUIRE(mol.size() == 6);
}

TEST_CASE("addH repositions existing terminal H to fit new geometry") {
    Molecule mol;
    // C bonded to another C, with 3 H in a bad (planar) arrangement
    mol.add_atom(6, 0, 0, 0);        // C0
    mol.add_atom(6, 1.54, 0, 0);     // C1 (heavy, fixed)
    mol.add_atom(1, -1.09, 0, 0);    // H2 (colinear, bad)
    mol.add_atom(1, 0, 1.09, 0);     // H3 (in-plane, bad)
    mol.add_atom(1, 0, -1.09, 0);    // H4 (in-plane, bad)
    mol.add_bond(0, 1);
    mol.add_bond(0, 2);
    mol.add_bond(0, 3);
    mol.add_bond(0, 4);

    // Add 0 extra H but reposition existing ones (count=0 tries to fill valence)
    // C already has 4 bonds. With count=0 it adds 1 more. Let's use a trick:
    // Actually, calling addh with count that results in same total should reposition.
    // For this test: remove one H, then addh to get it back with correct geometry.
    mol.remove_atom(4);  // remove H4
    REQUIRE(mol.size() == 4);

    // Now C0 has C1 + H2 + H3 = 3 bonds. addh adds 1 H = 4 total.
    int added = add_hydrogens_geom(mol, {0});
    REQUIRE(added == 1);
    REQUIRE(mol.size() == 5);

    // ALL H-C-C angles should now be ~109.5 (existing H were repositioned)
    for (int i = 2; i < 5; ++i) {
        if (mol.atoms[i].Z == 1) {
            double ang = mol.angle(i, 0, 1);
            REQUIRE_THAT(ang, WithinAbs(109.47, 5.0));
        }
    }

    // H-C-H angles should also be ~109.5
    std::vector<int> hs;
    for (int i = 0; i < mol.size(); ++i)
        if (mol.atoms[i].Z == 1) hs.push_back(i);
    REQUIRE(hs.size() == 3);
    REQUIRE_THAT(mol.angle(hs[0], 0, hs[1]), WithinAbs(109.47, 5.0));
    REQUIRE_THAT(mol.angle(hs[0], 0, hs[2]), WithinAbs(109.47, 5.0));
    REQUIRE_THAT(mol.angle(hs[1], 0, hs[2]), WithinAbs(109.47, 5.0));
}

TEST_CASE("addH on hydrogen creates H-H") {
    Molecule mol;
    mol.add_atom(1, 0, 0, 0);

    int added = add_hydrogens_geom(mol, {0});
    REQUIRE(added >= 1);
    REQUIRE(mol.size() >= 2);
    REQUIRE(mol.has_bond(0, 1));
}
