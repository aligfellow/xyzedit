#pragma once

namespace xyzedit {

// View/interaction actions bound to keys. These are the toolkit-neutral gestures
// that both frontends share; command-bar and merge/click actions are handled
// elsewhere (through the ':' command system and handle_atom_click).
enum class InputAction {
    NoAction,  // named to avoid the X11 `None` macro
    RotateUp, RotateDown, RotateLeft, RotateRight,
    PanUp, PanDown, PanLeft, PanRight,
    ZoomIn, ZoomOut, ResetView,
    ToggleNumbers, ToggleSymbols, ToggleBonds, ToggleLengths,
    FontInc, FontDec,
    AtomBigger, AtomSmaller,
    BondThicker, BondThinner,
    OutlineThicker, OutlineThinner,
    GrowSelection, ShrinkSelection,
    CopySelection, PasteSelection,
    NudgePlus, NudgeMinus,
    DumpXyz,
    NextFrame, PrevFrame,               // read mode: Enter / Backspace
    TogglePlay, PlayFaster, PlaySlower, // read mode: Space / + / -
    ToggleReadMode,                     // 'v' anywhere, 'i' inside read mode
};

// Non-character keys, normalized across toolkits (X11 keysyms / FLTK FL_* keys).
enum class SpecialKey { NoKey, Up, Down, Left, Right, Enter, Backspace };  // NoKey avoids the X11 `None` macro

// App-level mode: Read is the read-only trajectory viewer (issue #58).
enum class AppMode { Edit, Read };

// A normalized key event. `ch` is the effective printable character as typed
// (case-sensitive, 0 if none); `special` is a non-character key; `ctrl` marks the
// shortcut modifier (Ctrl, Command on macOS, or Super on Linux). Each frontend
// normalizes its event for map_key so the binding table lives in exactly one place.
struct KeyEvent {
    char ch = 0;
    SpecialKey special = SpecialKey::NoKey;
    bool ctrl = false;
};

// The single source of truth for view/interaction key bindings. Returns
// InputAction::NoAction for anything unbound (e.g. ':' , '@', 'h'),
// which the frontend is then free to handle itself. Read mode adds frame/play keys
// and shadows the nudge keys (+/-) with playback speed.
InputAction map_key(const KeyEvent& ev, AppMode mode);

}  // namespace xyzedit
