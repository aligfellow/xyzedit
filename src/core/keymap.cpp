#include "core/keymap.h"

namespace xyzedit {

InputAction map_key(const KeyEvent& ev, AppMode mode) {
    if (ev.ctrl) {
        switch (ev.ch) {
            case 'c': case 'C': return InputAction::CopySelection;
            case 'v': case 'V': return InputAction::PasteSelection;
            default: return InputAction::NoAction;
        }
    }

    if (mode == AppMode::Read) {
        switch (ev.special) {
            case SpecialKey::Enter:     return InputAction::NextFrame;
            case SpecialKey::Backspace: return InputAction::PrevFrame;
            default: break;
        }
        switch (ev.ch) {
            case ' ': return InputAction::TogglePlay;
            case '+':
            case '=': return InputAction::PlayFaster;  // shadows nudge (an edit)
            case '-': return InputAction::PlaySlower;
            case 'i': return InputAction::ToggleReadMode;  // vim: i to edit
            default: break;
        }
    }

    switch (ev.special) {
        case SpecialKey::Up:    return InputAction::RotateUp;
        case SpecialKey::Down:  return InputAction::RotateDown;
        case SpecialKey::Left:  return InputAction::RotateLeft;
        case SpecialKey::Right: return InputAction::RotateRight;
        default: break;
    }

    switch (ev.ch) {
        case 'w': return InputAction::PanUp;
        case 's': return InputAction::PanDown;
        case 'a': return InputAction::PanLeft;
        case 'd': return InputAction::PanRight;
        case '1': return InputAction::ZoomIn;
        case '2': return InputAction::ZoomOut;
        case 'f': return InputAction::ResetView;
        case 'n': return InputAction::ToggleNumbers;
        case 't': return InputAction::ToggleSymbols;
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
        case 'v': return InputAction::ToggleReadMode;
        default:  return InputAction::NoAction;
    }
}

}  // namespace xyzedit
