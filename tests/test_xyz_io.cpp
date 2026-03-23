#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <cstdio>
#include <fstream>

#include "core/xyz_io.h"

using namespace xyzedit;
using Catch::Matchers::WithinAbs;

TEST_CASE("Read XYZ file") {
    // Write a temporary XYZ file
    const char* tmpfile = "/tmp/xyzedit_test.xyz";
    {
        std::ofstream out(tmpfile);
        out << "3\n";
        out << "water\n";
        out << "O    0.000    0.000    0.117\n";
        out << "H    0.000    0.757   -0.469\n";
        out << "H    0.000   -0.757   -0.469\n";
    }

    auto mol = read_xyz(tmpfile);
    REQUIRE(mol.size() == 3);
    REQUIRE(mol.atoms[0].Z == 8);   // oxygen
    REQUIRE(mol.atoms[0].symbol == "O");
    REQUIRE(mol.atoms[1].Z == 1);   // hydrogen
    REQUIRE(mol.atoms[2].Z == 1);
    REQUIRE_THAT(mol.atoms[0].x, WithinAbs(0.0, 1e-6));
    REQUIRE_THAT(mol.atoms[0].z, WithinAbs(0.117, 1e-6));

    // Bonds should be detected
    REQUIRE(mol.has_bond(0, 1));
    REQUIRE(mol.has_bond(0, 2));
    REQUIRE_FALSE(mol.has_bond(1, 2));

    std::remove(tmpfile);
}

TEST_CASE("Write XYZ file") {
    Molecule mol;
    mol.add_atom(6, 1.0, 2.0, 3.0);
    mol.add_atom(1, 4.0, 5.0, 6.0);
    mol.filename = "test";

    const char* tmpfile = "/tmp/xyzedit_test_write.xyz";
    write_xyz(mol, tmpfile);

    // Read it back
    auto mol2 = read_xyz(tmpfile);
    REQUIRE(mol2.size() == 2);
    REQUIRE(mol2.atoms[0].Z == 6);
    REQUIRE_THAT(mol2.atoms[0].x, WithinAbs(1.0, 1e-6));
    REQUIRE_THAT(mol2.atoms[1].x, WithinAbs(4.0, 1e-6));

    std::remove(tmpfile);
}

TEST_CASE("Read XYZ - missing file throws") {
    REQUIRE_THROWS(read_xyz("/tmp/nonexistent_xyz_file_12345.xyz"));
}
