#include "core/keymap.h"

namespace xyzedit {

InputAction map_key(const KeyEvent& ev) {
    // Ctrl chords (undo/redo, etc.) are handled by the frontends, not here.
    if (ev.ctrl) return InputAction::NoAction;

    switch (ev.special) {
        case SpecialKey::Up:    return InputAction::RotateUp;
        case SpecialKey::Down:  return InputAction::RotateDown;
        case SpecialKey::Left:  return InputAction::RotateLeft;
        case SpecialKey::Right: return InputAction::RotateRight;
        case SpecialKey::NoKey: break;
    }

    switch (ev.ch) {
        case 'w': return InputAction::PanUp;
        case 's': return InputAction::PanDown;
        case 'a': return InputAction::PanLeft;
        case 'd': return InputAction::PanRight;
        case '1': return InputAction::ZoomIn;
        case '2': return InputAction::ZoomOut;
        case 'n': return InputAction::ToggleNumbers;
        case 'b': return InputAction::ToggleBonds;
        case 'l': return InputAction::ToggleLengths;
        case '4': return InputAction::FontInc;
        case '3': return InputAction::FontDec;
        case '6': return InputAction::AtomBigger;
        case '5': return InputAction::AtomSmaller;
        case '8': return InputAction::BondThicker;
        case '7': return InputAction::BondThinner;
        case '0': return InputAction::OutlineThicker;
        case '9': return InputAction::OutlineThinner;
        case 'g': return InputAction::GrowSelection;
        case 'G': return InputAction::ShrinkSelection;
        case '+':
        case '=': return InputAction::NudgePlus;
        case '-': return InputAction::NudgeMinus;
        case 'z': return InputAction::DumpXyz;
        default:  return InputAction::NoAction;
    }
}

}  // namespace xyzedit
