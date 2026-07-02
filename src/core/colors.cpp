#include "core/colors.h"

namespace xyzedit {
namespace colors {

// Live theme values (set by apply()). Atom colours are CPK (see elements.cpp)
// and are deliberately NOT themed.
uint32_t BG_VIEWPORT    = 0x1e1e1e;
uint32_t BG_PANEL       = 0x252526;
uint32_t BG_TOOLBAR     = 0x333333;
uint32_t BG_STATUSBAR   = 0x1e1e1e;
uint32_t BG_CMDBAR      = 0x2d2d30;
uint32_t TEXT_PRIMARY   = 0xd4d4d4;
uint32_t TEXT_DIM       = 0x858585;
uint32_t SELECTION_COLOR = 0xFFD700;
uint32_t HOT_ATOM_COLOR  = 0xFF4444;
uint32_t TARGET_COLOR    = 0x44FF44;
uint32_t BOND_COLOR      = 0xC0C0C0;

namespace {

// A base16 palette. base[0..7] run darkest-background to lightest-foreground;
// base[8..15] are accents: red, orange, yellow, green, cyan, blue, magenta, brown.
// A "theme" is just one of these; every UI role below is expressed as a level, so
// dropping in any base16 palette re-themes the whole app.
struct Base16 { uint32_t base[16]; };

void apply_base16(const Base16& p) {
    BG_VIEWPORT     = p.base[0x0];  // editor / main viewport
    BG_PANEL        = p.base[0x1];  // sidebar
    BG_TOOLBAR      = p.base[0x2];  // controls / tab bar
    BG_STATUSBAR    = p.base[0x0];
    BG_CMDBAR       = p.base[0x1];  // command input strip
    TEXT_PRIMARY    = p.base[0x5];  // default foreground
    TEXT_DIM        = p.base[0x3];  // comments / secondary
    BOND_COLOR      = p.base[0x4];
    SELECTION_COLOR = p.base[0xA];  // yellow accent (selection ring)
    HOT_ATOM_COLOR  = p.base[0x8];  // red accent (expendable ring)
    TARGET_COLOR    = p.base[0xB];  // green accent (merge target)
}

// Built-in themes. VS Code-derived greys with base16 structure and accents that
// stay legible on both dark and light backgrounds.
const Base16 DARK = {{
    0x1e1e1e, 0x252526, 0x333333, 0x858585, 0xb0b0b0, 0xd4d4d4, 0xe8e8e8, 0xffffff,
    0xf44747, 0xce9178, 0xffd700, 0x4ec9b0, 0x56b6c2, 0x569cd6, 0xc586c0, 0xd7ba7d,
}};
const Base16 LIGHT = {{
    0xffffff, 0xf3f3f3, 0xe0e0e0, 0xa0a0a0, 0x6e6e6e, 0x333333, 0x202020, 0x000000,
    0xc0392b, 0xd35400, 0xb58900, 0x2e7d32, 0x00838f, 0x1565c0, 0x6a1b9a, 0x8d6e63,
}};

}  // namespace

void apply(const std::string& name) {
    apply_base16(name == "light" ? LIGHT : DARK);
}

}  // namespace colors
}  // namespace xyzedit
