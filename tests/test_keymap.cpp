#include <catch2/catch_test_macros.hpp>

#include "core/keymap.h"

using namespace xyzedit;

namespace {
InputAction ch(char c, bool ctrl = false, AppMode mode = AppMode::Edit) {
    KeyEvent ev;
    ev.ch = c;
    ev.ctrl = ctrl;
    return map_key(ev, mode);
}
InputAction special(SpecialKey sk, AppMode mode = AppMode::Edit) {
    KeyEvent ev;
    ev.special = sk;
    return map_key(ev, mode);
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
    REQUIRE(ch('f') == InputAction::ResetView);
    REQUIRE(ch('f', false, AppMode::Read) == InputAction::ResetView);  // fit works while reading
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
    REQUIRE(ch('t') == InputAction::ToggleSymbols);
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

TEST_CASE("map_key - copy/paste shortcuts work in edit and read modes") {
    for (auto mode : {AppMode::Edit, AppMode::Read}) {
        REQUIRE(ch('c', true, mode) == InputAction::CopySelection);
        REQUIRE(ch('C', true, mode) == InputAction::CopySelection);
        REQUIRE(ch('v', true, mode) == InputAction::PasteSelection);
        REQUIRE(ch('V', true, mode) == InputAction::PasteSelection);
    }
}

TEST_CASE("map_key - read-mode keys only bind in read mode") {
    // Edit mode: Enter/Backspace/Space/i are free (command bar owns Enter/Bksp there).
    REQUIRE(special(SpecialKey::Enter) == InputAction::NoAction);
    REQUIRE(special(SpecialKey::Backspace) == InputAction::NoAction);
    REQUIRE(ch(' ') == InputAction::NoAction);
    REQUIRE(ch('i') == InputAction::NoAction);

    REQUIRE(special(SpecialKey::Enter, AppMode::Read) == InputAction::NextFrame);
    REQUIRE(special(SpecialKey::Backspace, AppMode::Read) == InputAction::PrevFrame);
    REQUIRE(ch(' ', false, AppMode::Read) == InputAction::TogglePlay);
    REQUIRE(ch('i', false, AppMode::Read) == InputAction::ToggleReadMode);
}

TEST_CASE("map_key - v toggles read mode everywhere; +/- become speed in read mode") {
    REQUIRE(ch('v') == InputAction::ToggleReadMode);
    REQUIRE(ch('v', false, AppMode::Read) == InputAction::ToggleReadMode);
    REQUIRE(ch('+', false, AppMode::Read) == InputAction::PlayFaster);  // shadows nudge
    REQUIRE(ch('=', false, AppMode::Read) == InputAction::PlayFaster);
    REQUIRE(ch('-', false, AppMode::Read) == InputAction::PlaySlower);
    // View keys stay live inside read mode.
    REQUIRE(ch('w', false, AppMode::Read) == InputAction::PanUp);
    REQUIRE(special(SpecialKey::Up, AppMode::Read) == InputAction::RotateUp);
}
