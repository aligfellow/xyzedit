#pragma once

namespace xyzedit {

// View/interaction actions bound to keys. These are the toolkit-neutral gestures
// that both frontends share; command-bar and merge/click actions are handled
// elsewhere (through the ':' command system and handle_atom_click).
enum class InputAction {
    NoAction,  // named to avoid the X11 `None` macro
    RotateUp, RotateDown, RotateLeft, RotateRight,
    PanUp, PanDown, PanLeft, PanRight,
    ZoomIn, ZoomOut,
    ToggleNumbers, ToggleBonds, ToggleLengths,
    FontInc, FontDec,
    AtomBigger, AtomSmaller,
    BondThicker, BondThinner,
    OutlineThicker, OutlineThinner,
    GrowSelection, ShrinkSelection,
    NudgePlus, NudgeMinus,
    DumpXyz,
    NextFrame, PrevFrame,               // read mode: Enter / Backspace
    TogglePlay, PlayFaster, PlaySlower, // read mode: Space / + / -
    ToggleReadMode,                     // 'v' anywhere, 'i' inside read mode
};

// Non-character keys, normalized across toolkits (X11 keysyms / FLTK FL_* keys).
enum class SpecialKey { NoKey, Up, Down, Left, Right, Enter, Backspace };  // NoKey avoids the X11 `None` macro

// App-level mode: Edit is the full editor; Read is the read-only trajectory
// viewer (issue #58) where Enter/Backspace/Space step and play frames.
enum class AppMode { Edit, Read };

// A normalized key event. `ch` is the effective printable character as typed
// (case-sensitive, 0 if none); `special` is a non-character key; `ctrl` marks the
// control modifier. Each frontend fills this from its own event and hands it to
// map_key so the binding table lives in exactly one place.
struct KeyEvent {
    char ch = 0;
    SpecialKey special = SpecialKey::NoKey;
    bool ctrl = false;
};

// The single source of truth for view/interaction key bindings. Returns
// InputAction::NoAction for anything unbound (e.g. ':' , '@', 'h', or any Ctrl chord),
// which the frontend is then free to handle itself. Read mode adds frame/play keys
// and shadows the nudge keys (+/-) with playback speed.
InputAction map_key(const KeyEvent& ev, AppMode mode);

}  // namespace xyzedit
