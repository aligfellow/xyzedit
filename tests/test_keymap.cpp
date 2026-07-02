#include <catch2/catch_test_macros.hpp>

#include "core/keymap.h"

using namespace xyzedit;

namespace {
InputAction ch(char c, bool ctrl = false) {
    KeyEvent ev;
    ev.ch = c;
    ev.ctrl = ctrl;
    return map_key(ev);
}
InputAction special(SpecialKey sk) {
    KeyEvent ev;
    ev.special = sk;
    return map_key(ev);
}
}  // namespace

TEST_CASE("map_key - arrows rotate") {
    REQUIRE(special(SpecialKey::Up) == InputAction::RotateUp);
    REQUIRE(special(SpecialKey::Down) == InputAction::RotateDown);
    REQUIRE(special(SpecialKey::Left) == InputAction::RotateLeft);
    REQUIRE(special(SpecialKey::Right) == InputAction::RotateRight);
}

TEST_CASE("map_key - wasd pan") {
    REQUIRE(ch('w') == InputAction::PanUp);
    REQUIRE(ch('s') == InputAction::PanDown);
    REQUIRE(ch('a') == InputAction::PanLeft);
    REQUIRE(ch('d') == InputAction::PanRight);
}

TEST_CASE("map_key - zoom is 1/2, font is 3/4 (number row, layout-independent)") {
    REQUIRE(ch('1') == InputAction::ZoomIn);
    REQUIRE(ch('2') == InputAction::ZoomOut);
    REQUIRE(ch('3') == InputAction::FontDec);
    REQUIRE(ch('4') == InputAction::FontInc);
    REQUIRE(ch('5') == InputAction::AtomSmaller);
    REQUIRE(ch('6') == InputAction::AtomBigger);
    REQUIRE(ch('/') == InputAction::NoAction);   // removed (#12)
    REQUIRE(ch('\\') == InputAction::NoAction);
    REQUIRE(ch('[') == InputAction::NoAction);   // moved to 3/4
    REQUIRE(ch(']') == InputAction::NoAction);
}

TEST_CASE("map_key - toggles, font, grow/shrink, nudge, dump") {
    REQUIRE(ch('n') == InputAction::ToggleNumbers);
    REQUIRE(ch('b') == InputAction::ToggleBonds);
    REQUIRE(ch('l') == InputAction::ToggleLengths);
    REQUIRE(ch('3') == InputAction::FontDec);
    REQUIRE(ch('4') == InputAction::FontInc);
    REQUIRE(ch('g') == InputAction::GrowSelection);
    REQUIRE(ch('G') == InputAction::ShrinkSelection);  // g/G consistent across frontends
    REQUIRE(ch('+') == InputAction::NudgePlus);
    REQUIRE(ch('=') == InputAction::NudgePlus);
    REQUIRE(ch('-') == InputAction::NudgeMinus);
    REQUIRE(ch('z') == InputAction::DumpXyz);
}

TEST_CASE("map_key - unbound and ctrl chords yield NoAction") {
    REQUIRE(ch('h') == InputAction::NoAction);   // frontend-specific help
    REQUIRE(ch(':') == InputAction::NoAction);
    REQUIRE(ch('@') == InputAction::NoAction);
    REQUIRE(ch('x') == InputAction::NoAction);
    REQUIRE(ch('z', /*ctrl=*/true) == InputAction::NoAction);  // Ctrl+Z handled by frontend
    REQUIRE(ch('g', /*ctrl=*/true) == InputAction::NoAction);
}
