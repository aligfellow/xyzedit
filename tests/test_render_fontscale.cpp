#include <catch2/catch_test_macros.hpp>

#include "core/molecule.h"
#include "core/render.h"

using namespace xyzedit;

static int label_size_at(double font_scale, double zoom) {
    Molecule mol;
    mol.add_atom(6, 0, 0, 0);
    mol.add_atom(1, 1.0, 0, 0);
    Mat3 rot;  // identity
    auto scene = build_scene(mol, rot, zoom, 0, 0, 0, 0, 0, 200, 200,
                             /*selection*/ {}, /*highlight*/ false,
                             /*show_numbers*/ true, /*show_symbols*/ false,
                             /*show_bonds*/ true,
                             /*show_lengths*/ false, font_scale, 0x1e1e1e);
    REQUIRE(!scene.atoms.empty());
    return scene.atoms[0].label_size;
}

TEST_CASE("font_scale changes atom label size at default zoom") {
    // At default zoom (40), the atom-number label size should grow with font_scale,
    // within the clamp [6, 28].
    int small = label_size_at(0.7, 40.0);
    int large = label_size_at(2.5, 40.0);
    INFO("small=" << small << " large=" << large);
    REQUIRE(large > small);
}

TEST_CASE("font_scale stays effective even at high zoom") {
    // With the generous clamp, font scaling still visibly changes the label size
    // when zoomed in (previously both saturated at the max, so 3/4 looked dead).
    int a = label_size_at(1.0, 200.0);
    int b = label_size_at(2.5, 200.0);
    INFO("a=" << a << " b=" << b);
    REQUIRE(b > a);
}
