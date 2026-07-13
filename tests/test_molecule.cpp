#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <algorithm>
#include <cmath>

#include "core/molecule.h"

using namespace xyzedit;
using Catch::Matchers::WithinAbs;

TEST_CASE("Molecule add/remove atoms") {
    Molecule mol;
    int idx = mol.add_atom(6, 0, 0, 0);  // carbon at origin
    REQUIRE(idx == 0);
    REQUIRE(mol.size() == 1);
    REQUIRE(mol.atoms[0].Z == 6);
    REQUIRE(mol.atoms[0].symbol == "C");

    mol.add_atom(1, 1.0, 0, 0);  // hydrogen
    REQUIRE(mol.size() == 2);

    mol.remove_atom(0);
    REQUIRE(mol.size() == 1);
    REQUIRE(mol.atoms[0].Z == 1);  // hydrogen is now index 0
}

TEST_CASE("Molecule bonds") {
    Molecule mol;
    mol.add_atom(6, 0, 0, 0);
    mol.add_atom(6, 1.54, 0, 0);
    mol.add_atom(6, 3.08, 0, 0);

    mol.add_bond(0, 1);
    mol.add_bond(1, 2);

    REQUIRE(mol.has_bond(0, 1));
    REQUIRE(mol.has_bond(1, 0));
    REQUIRE(mol.has_bond(1, 2));
    REQUIRE_FALSE(mol.has_bond(0, 2));

    mol.remove_bond(0, 1);
    REQUIRE_FALSE(mol.has_bond(0, 1));
}

TEST_CASE("Molecule bond detection") {
    Molecule mol;
    // Two carbons at typical C-C distance
    mol.add_atom(6, 0, 0, 0);
    mol.add_atom(6, 1.54, 0, 0);
    // A far-away atom (should not bond)
    mol.add_atom(6, 10.0, 0, 0);

    mol.detect_bonds();
    REQUIRE(mol.has_bond(0, 1));
    REQUIRE_FALSE(mol.has_bond(0, 2));
    REQUIRE_FALSE(mol.has_bond(1, 2));
}

TEST_CASE("Molecule distance") {
    Molecule mol;
    mol.add_atom(6, 0, 0, 0);
    mol.add_atom(6, 1.54, 0, 0);

    REQUIRE_THAT(mol.distance(0, 1), WithinAbs(1.54, 1e-6));
}

TEST_CASE("Molecule angle") {
    Molecule mol;
    mol.add_atom(1, 1, 0, 0);
    mol.add_atom(6, 0, 0, 0);
    mol.add_atom(1, 0, 1, 0);

    REQUIRE_THAT(mol.angle(0, 1, 2), WithinAbs(90.0, 1e-6));
}

TEST_CASE("Molecule torsion") {
    Molecule mol;
    // eclipsed conformation
    mol.add_atom(1, 1, 0, 0);
    mol.add_atom(6, 0, 0, 0);
    mol.add_atom(6, 0, 0, 1.54);
    mol.add_atom(1, 1, 0, 1.54);

    double t = mol.torsion(0, 1, 2, 3);
    REQUIRE_THAT(t, WithinAbs(0.0, 1e-6));
}

TEST_CASE("Ring detection") {
    Molecule mol;
    // Square: 0-1-2-3-0
    mol.add_atom(6, 0, 0, 0);
    mol.add_atom(6, 1.5, 0, 0);
    mol.add_atom(6, 1.5, 1.5, 0);
    mol.add_atom(6, 0, 1.5, 0);

    mol.add_bond(0, 1);
    mol.add_bond(1, 2);
    mol.add_bond(2, 3);
    mol.add_bond(3, 0);

    REQUIRE(mol.in_same_ring(0, 1));
    REQUIRE(mol.in_same_ring(1, 2));
    REQUIRE(mol.in_same_ring(2, 3));
    REQUIRE(mol.in_same_ring(3, 0));
}

TEST_CASE("Ring detection - no ring") {
    Molecule mol;
    // Linear: 0-1-2
    mol.add_atom(6, 0, 0, 0);
    mol.add_atom(6, 1.5, 0, 0);
    mol.add_atom(6, 3.0, 0, 0);

    mol.add_bond(0, 1);
    mol.add_bond(1, 2);

    REQUIRE_FALSE(mol.in_same_ring(0, 1));
    REQUIRE_FALSE(mol.in_same_ring(1, 2));
}

TEST_CASE("Downstream atoms") {
    Molecule mol;
    // Chain: 0-1-2-3
    mol.add_atom(6, 0, 0, 0);
    mol.add_atom(6, 1.5, 0, 0);
    mol.add_atom(6, 3.0, 0, 0);
    mol.add_atom(6, 4.5, 0, 0);

    mol.add_bond(0, 1);
    mol.add_bond(1, 2);
    mol.add_bond(2, 3);

    auto ds = mol.downstream(1, 2);
    REQUIRE(ds.size() == 2);
    // Should contain 2 and 3
    bool has2 = std::find(ds.begin(), ds.end(), 2) != ds.end();
    bool has3 = std::find(ds.begin(), ds.end(), 3) != ds.end();
    REQUIRE(has2);
    REQUIRE(has3);
}

TEST_CASE("Set distance - linear chain") {
    Molecule mol;
    mol.add_atom(6, 0, 0, 0);
    mol.add_atom(6, 1.54, 0, 0);
    mol.add_atom(6, 3.08, 0, 0);

    mol.add_bond(0, 1);
    mol.add_bond(1, 2);

    auto result = mol.set_distance(0, 1, 2.0);
    REQUIRE(result.ok);
    REQUIRE_THAT(mol.distance(0, 1), WithinAbs(2.0, 1e-6));
    // Atom 2 should have moved too (downstream)
    REQUIRE_THAT(mol.distance(1, 2), WithinAbs(1.54, 1e-6));
}

TEST_CASE("Set distance - ring refused") {
    Molecule mol;
    mol.add_atom(6, 0, 0, 0);
    mol.add_atom(6, 1.5, 0, 0);
    mol.add_atom(6, 1.5, 1.5, 0);
    mol.add_atom(6, 0, 1.5, 0);

    mol.add_bond(0, 1);
    mol.add_bond(1, 2);
    mol.add_bond(2, 3);
    mol.add_bond(3, 0);

    auto result = mol.set_distance(0, 1, 2.0);
    REQUIRE_FALSE(result.ok);
    REQUIRE(result.msg.find("ring") != std::string::npos);
}

TEST_CASE("Set angle - ring atoms i-j with external k allowed") {
    // Square ring of atoms 0-1-2-3, plus an external atom 4 bonded to ring atom 1.
    // Angle 0-1-4: the i-j bond (0-1) is a ring bond, but the rotation is around
    // the j-k bond (1-4), which is NOT in the ring. Only atom 4 moves, so this
    // must be allowed (regression test for issue #15).
    Molecule mol;
    mol.add_atom(6, 0, 0, 0);    // 0 (ring)
    mol.add_atom(6, 1.5, 0, 0);  // 1 (ring)
    mol.add_atom(6, 1.5, 1.5, 0);// 2 (ring)
    mol.add_atom(6, 0, 1.5, 0);  // 3 (ring)
    mol.add_atom(1, 2.5, 0, 0);  // 4 (external, bonded to 1)

    mol.add_bond(0, 1);
    mol.add_bond(1, 2);
    mol.add_bond(2, 3);
    mol.add_bond(3, 0);
    mol.add_bond(1, 4);

    auto result = mol.set_angle(0, 1, 4, 90.0);
    REQUIRE(result.ok);
    REQUIRE_THAT(mol.angle(0, 1, 4), WithinAbs(90.0, 1e-6));
}

TEST_CASE("Set angle - ring j-k bond still refused") {
    // Angle 4-0-1 where the j-k bond (0-1) is a ring bond. Rotating around it
    // would deform the ring, so this must still be refused.
    Molecule mol;
    mol.add_atom(6, 0, 0, 0);    // 0 (ring)
    mol.add_atom(6, 1.5, 0, 0);  // 1 (ring)
    mol.add_atom(6, 1.5, 1.5, 0);// 2 (ring)
    mol.add_atom(6, 0, 1.5, 0);  // 3 (ring)
    mol.add_atom(1, -1.0, 0, 0); // 4 (external, bonded to 0)

    mol.add_bond(0, 1);
    mol.add_bond(1, 2);
    mol.add_bond(2, 3);
    mol.add_bond(3, 0);
    mol.add_bond(0, 4);

    auto result = mol.set_angle(4, 0, 1, 90.0);
    REQUIRE_FALSE(result.ok);
    REQUIRE(result.msg.find("ring") != std::string::npos);
}

TEST_CASE("Set angle - reference atom in rotated ring refused (i-k)") {
    // Square ring 0-1-2-3-0. Angle i=0, j=1, k=3: the j-k pair (1-3) is NOT a bond,
    // so the j-k ring guard does not fire, yet rotating downstream(1,3) - which loops
    // back around the ring and contains the reference atom 0 - would move atom 0 and
    // distort the ring. The i-in-downstream guard must catch this (regression, #15).
    Molecule mol;
    mol.add_atom(6, 0, 0, 0);    // 0
    mol.add_atom(6, 1.5, 0, 0);  // 1
    mol.add_atom(6, 1.5, 1.5, 0);// 2
    mol.add_atom(6, 0, 1.5, 0);  // 3
    mol.add_bond(0, 1);
    mol.add_bond(1, 2);
    mol.add_bond(2, 3);
    mol.add_bond(3, 0);

    REQUIRE_FALSE(mol.has_bond(1, 3));  // j-k guard cannot apply
    auto result = mol.set_angle(0, 1, 3, 90.0);
    REQUIRE_FALSE(result.ok);
    REQUIRE(result.msg.find("ring") != std::string::npos);
}

TEST_CASE("Set torsion - reference atom in rotated ring refused") {
    // Same square ring. Torsion i=0, j=1, k=3, l=2: j-k (1-3) is not a bond, but
    // downstream(1,3) contains the fixed reference atom 0, so refuse (issue #15 dihedral).
    Molecule mol;
    mol.add_atom(6, 0, 0, 0);    // 0
    mol.add_atom(6, 1.5, 0, 0);  // 1
    mol.add_atom(6, 1.5, 1.5, 0);// 2
    mol.add_atom(6, 0, 1.5, 0);  // 3
    mol.add_bond(0, 1);
    mol.add_bond(1, 2);
    mol.add_bond(2, 3);
    mol.add_bond(3, 0);

    auto result = mol.set_torsion(0, 1, 3, 2, 90.0);
    REQUIRE_FALSE(result.ok);
    REQUIRE(result.msg.find("ring") != std::string::npos);
}

TEST_CASE("Downstream trees overlap for ring neighbours (invert guard premise)") {
    // The :inv overlap guard refuses when two substituent trees around a centre
    // share atoms. Verify the premise: neighbours joined in a ring produce
    // overlapping downstream() sets, while independent substituents do not (#14).
    SECTION("ring neighbours overlap") {
        // Centre 0 with ring 0-1-2 (1 and 2 bonded to each other and to 0).
        Molecule mol;
        mol.add_atom(6, 0, 0, 0);    // 0 (centre)
        mol.add_atom(6, 1, 0, 0);    // 1
        mol.add_atom(6, 0.5, 1, 0);  // 2
        mol.add_bond(0, 1);
        mol.add_bond(0, 2);
        mol.add_bond(1, 2);
        auto a = mol.downstream(0, 1), b = mol.downstream(0, 2);
        bool overlap = std::any_of(b.begin(), b.end(),
            [&](int x) { return std::find(a.begin(), a.end(), x) != a.end(); });
        REQUIRE(overlap);
    }
    SECTION("independent substituents do not overlap") {
        // Centre 0 with four separate terminal substituents.
        Molecule mol;
        mol.add_atom(6, 0, 0, 0);     // 0 (centre)
        mol.add_atom(1, 1, 0, 0);     // 1
        mol.add_atom(1, -1, 0, 0);    // 2
        mol.add_atom(1, 0, 1, 0);     // 3
        mol.add_atom(1, 0, -1, 0);    // 4
        for (int n = 1; n <= 4; ++n) mol.add_bond(0, n);
        auto a = mol.downstream(0, 1), b = mol.downstream(0, 2);
        bool overlap = std::any_of(b.begin(), b.end(),
            [&](int x) { return std::find(a.begin(), a.end(), x) != a.end(); });
        REQUIRE_FALSE(overlap);
    }
}

TEST_CASE("Centroid") {
    Molecule mol;
    mol.add_atom(6, 0, 0, 0);
    mol.add_atom(6, 2, 0, 0);
    mol.add_atom(6, 0, 2, 0);

    double cx, cy, cz;
    mol.centroid(cx, cy, cz);
    REQUIRE_THAT(cx, WithinAbs(2.0 / 3.0, 1e-6));
    REQUIRE_THAT(cy, WithinAbs(2.0 / 3.0, 1e-6));
    REQUIRE_THAT(cz, WithinAbs(0.0, 1e-6));
}

TEST_CASE("Remove atom updates bonds") {
    Molecule mol;
    mol.add_atom(6, 0, 0, 0);    // 0
    mol.add_atom(6, 1.5, 0, 0);  // 1
    mol.add_atom(6, 3.0, 0, 0);  // 2

    mol.add_bond(0, 1);
    mol.add_bond(1, 2);

    mol.remove_atom(0);
    // Old 1 is now 0, old 2 is now 1
    REQUIRE(mol.size() == 2);
    REQUIRE(mol.has_bond(0, 1));
}

TEST_CASE("Mirror flips chirality but preserves the geometry") {
    Molecule mol;
    mol.add_atom(6,  0.00,  0.00,  0.00);  // stereocentre
    mol.add_atom(1,  0.63,  0.63,  0.63);
    mol.add_atom(9, -0.63, -0.63,  0.63);
    mol.add_atom(17, 0.63, -0.63, -0.63);
    mol.add_atom(35, -0.63, 0.63, -0.63);
    for (int i = 1; i < 5; ++i) mol.add_bond(0, i);

    auto chirality = [&] {
        Vec3 a{mol.atoms[1].x - mol.atoms[0].x, mol.atoms[1].y - mol.atoms[0].y, mol.atoms[1].z - mol.atoms[0].z};
        Vec3 b{mol.atoms[2].x - mol.atoms[0].x, mol.atoms[2].y - mol.atoms[0].y, mol.atoms[2].z - mol.atoms[0].z};
        Vec3 c{mol.atoms[3].x - mol.atoms[0].x, mol.atoms[3].y - mol.atoms[0].y, mol.atoms[3].z - mol.atoms[0].z};
        return a.dot(b.cross(c));  // signed volume: sign is the handedness
    };
    double before = chirality();
    double d01 = mol.distance(0, 1), d12 = mol.distance(1, 2);
    double cx0, cy0, cz0;
    mol.centroid(cx0, cy0, cz0);

    mol.mirror();

    REQUIRE(chirality() * before < 0);                      // enantiomer
    REQUIRE_THAT(std::abs(chirality()), WithinAbs(std::abs(before), 1e-9));
    REQUIRE_THAT(mol.distance(0, 1), WithinAbs(d01, 1e-9));  // rigid: bond lengths kept
    REQUIRE_THAT(mol.distance(1, 2), WithinAbs(d12, 1e-9));
    double cx, cy, cz;
    mol.centroid(cx, cy, cz);
    REQUIRE_THAT(cx, WithinAbs(cx0, 1e-9));                  // centroid pinned (camera holds)
    REQUIRE_THAT(cy, WithinAbs(cy0, 1e-9));
    REQUIRE_THAT(cz, WithinAbs(cz0, 1e-9));
    REQUIRE(mol.modified);
}
