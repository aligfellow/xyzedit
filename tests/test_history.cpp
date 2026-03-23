#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "core/history.h"

using namespace xyzedit;
using Catch::Matchers::WithinAbs;

TEST_CASE("History undo/redo basic") {
    History hist;
    Molecule mol;
    mol.add_atom(6, 0, 0, 0);
    mol.add_atom(6, 1.5, 0, 0);

    // Save state, then modify
    hist.push(mol);
    mol.add_atom(8, 3.0, 0, 0);
    REQUIRE(mol.size() == 3);

    // Undo should restore 2-atom state
    REQUIRE(hist.undo(mol));
    REQUIRE(mol.size() == 2);

    // Redo should restore 3-atom state
    REQUIRE(hist.redo(mol));
    REQUIRE(mol.size() == 3);
}

TEST_CASE("History undo empty") {
    History hist;
    Molecule mol;
    mol.add_atom(6, 0, 0, 0);
    REQUIRE_FALSE(hist.undo(mol));
    REQUIRE(mol.size() == 1);  // unchanged
}

TEST_CASE("History redo cleared on new edit") {
    History hist;
    Molecule mol;
    mol.add_atom(6, 0, 0, 0);

    hist.push(mol);
    mol.add_atom(6, 1.5, 0, 0);  // state A -> B

    hist.undo(mol);               // back to A
    REQUIRE(mol.size() == 1);
    REQUIRE(hist.can_redo());

    hist.push(mol);               // new edit from A
    mol.add_atom(8, 3.0, 0, 0);  // state A -> C

    REQUIRE_FALSE(hist.can_redo());  // redo cleared
}

TEST_CASE("History multiple undo") {
    History hist;
    Molecule mol;

    // State 0: empty
    hist.push(mol);
    mol.add_atom(6, 0, 0, 0);  // State 1

    hist.push(mol);
    mol.add_atom(6, 1, 0, 0);  // State 2

    hist.push(mol);
    mol.add_atom(6, 2, 0, 0);  // State 3

    REQUIRE(mol.size() == 3);

    REQUIRE(hist.undo(mol));
    REQUIRE(mol.size() == 2);

    REQUIRE(hist.undo(mol));
    REQUIRE(mol.size() == 1);

    REQUIRE(hist.undo(mol));
    REQUIRE(mol.size() == 0);

    REQUIRE_FALSE(hist.undo(mol));  // nothing left
}
