#include <catch2/catch_test_macros.hpp>

#include "core/fragments.h"

using namespace xyzedit;

TEST_CASE("merge_fragment reports a valid new-atom range") {
    Molecule main;
    // Main: C-H
    main.add_atom(6, 0, 0, 0);   // 0
    main.add_atom(1, 1, 0, 0);   // 1 (target)
    main.add_bond(0, 1);

    Molecule frag;
    // Fragment: C-H (hot atom = C0)
    frag.add_atom(6, 0, 0, 0);   // 0 hot
    frag.add_atom(1, 1, 0, 0);   // 1 expendable
    frag.add_bond(0, 1);

    auto result = merge_fragment(main, frag, 1, 0);
    REQUIRE(result.ok);
    REQUIRE(result.new_bond_start >= 0);
    REQUIRE(result.new_bond_end >= result.new_bond_start);
    REQUIRE(result.new_bond_end < main.size());
}

