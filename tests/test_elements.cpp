#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "core/elements.h"

using namespace xyzedit;
using Catch::Matchers::WithinAbs;

TEST_CASE("Element symbols") {
    REQUIRE(element_symbol(1) == "H");
    REQUIRE(element_symbol(6) == "C");
    REQUIRE(element_symbol(7) == "N");
    REQUIRE(element_symbol(8) == "O");
    REQUIRE(element_symbol(26) == "Fe");
    REQUIRE(element_symbol(0) == "X");
}

TEST_CASE("Element number from symbol") {
    REQUIRE(element_number("H") == 1);
    REQUIRE(element_number("C") == 6);
    REQUIRE(element_number("Fe") == 26);
    REQUIRE(element_number("fe") == 26);  // case-insensitive
    REQUIRE(element_number("XX") == 0);   // unknown
}

TEST_CASE("VDW radii - Charry & Tkatchenko 2024") {
    // Values from xyzgraph vdw_radii.json, converted bohr -> Angstrom
    REQUIRE_THAT(vdw_radius(1), WithinAbs(1.6747, 1e-2));   // H
    REQUIRE_THAT(vdw_radius(6), WithinAbs(1.9101, 1e-2));   // C
    REQUIRE_THAT(vdw_radius(8), WithinAbs(1.7145, 1e-2));   // O
    REQUIRE(vdw_radius(26) > 2.0);  // Fe
}

TEST_CASE("CPK colors - from xyzrender") {
    REQUIRE(cpk_color(6) == 0x909090);   // carbon: gray
    REQUIRE(cpk_color(8) == 0xFF0D0D);   // oxygen: red
    REQUIRE(cpk_color(1) == 0xF0F0F0);   // hydrogen: off-white (dimmed from CPK 0xFFFFFF)
    REQUIRE(cpk_color(0) == 0x999999);   // dummy: gray
}
