#include <catch2/catch_test_macros.hpp>

#include <algorithm>

#include "core/optimizer.h"

using namespace xyzedit;

TEST_CASE("xtb_method_name maps every method") {
    CHECK(std::string(xtb_method_name(XtbMethod::GFNFF)) == "GFN-FF");
    CHECK(std::string(xtb_method_name(XtbMethod::GFN2)) == "GFN2-xTB");
    CHECK(std::string(xtb_method_name(XtbMethod::GXTB)) == "g-xTB");
}

TEST_CASE("expand_scope one shell includes neighbors") {
    Molecule mol;
    // 0-1-2-3 chain
    mol.add_atom(6, 0, 0, 0);
    mol.add_atom(6, 1, 0, 0);
    mol.add_atom(6, 2, 0, 0);
    mol.add_atom(6, 3, 0, 0);
    mol.add_bond(0, 1);
    mol.add_bond(1, 2);
    mol.add_bond(2, 3);

    auto scope = expand_scope(mol, {1}, 1);
    REQUIRE(scope.size() == 3);
    REQUIRE(std::find(scope.begin(), scope.end(), 0) != scope.end());
    REQUIRE(std::find(scope.begin(), scope.end(), 1) != scope.end());
    REQUIRE(std::find(scope.begin(), scope.end(), 2) != scope.end());
}

TEST_CASE("expand_scope two shells reaches farther atoms") {
    Molecule mol;
    // 0-1-2-3 chain
    mol.add_atom(6, 0, 0, 0);
    mol.add_atom(6, 1, 0, 0);
    mol.add_atom(6, 2, 0, 0);
    mol.add_atom(6, 3, 0, 0);
    mol.add_bond(0, 1);
    mol.add_bond(1, 2);
    mol.add_bond(2, 3);

    auto scope = expand_scope(mol, {1}, 2);
    REQUIRE(scope.size() == 4);
    REQUIRE(std::find(scope.begin(), scope.end(), 3) != scope.end());
}

