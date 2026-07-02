#include "core/colors.h"

namespace xyzedit {
namespace colors {

uint32_t BG_VIEWPORT    = 0x1e1e1e;
uint32_t BG_PANEL       = 0x2a2a2a;
uint32_t BG_TOOLBAR     = 0x444444;
uint32_t BG_STATUSBAR   = 0x1e1e1e;
uint32_t BG_CMDBAR      = 0x2f3138;
uint32_t TEXT_PRIMARY    = 0xf0f0f0;
uint32_t TEXT_DIM        = 0x999999;
uint32_t SELECTION_COLOR = 0xFFD700;
uint32_t HOT_ATOM_COLOR  = 0xFF4444;
uint32_t TARGET_COLOR    = 0x44FF44;
uint32_t BOND_COLOR      = 0xC0C0C0;

void apply(const std::string& name) {
    // VS Code-inspired palettes: subtle, muted, non-imposing greys.
    if (name == "light") {
        BG_VIEWPORT    = 0xffffff;  // editor
        BG_PANEL       = 0xf3f3f3;  // sidebar
        BG_TOOLBAR     = 0xe7e7e7;  // controls
        BG_STATUSBAR   = 0xececec;
        BG_CMDBAR      = 0xeaeaea;  // input strip
        TEXT_PRIMARY    = 0x333333;
        TEXT_DIM        = 0x808080;
        SELECTION_COLOR = 0xCC8800;
        HOT_ATOM_COLOR  = 0xCC0000;
        TARGET_COLOR    = 0x008800;
        BOND_COLOR      = 0x333333;
    } else {
        BG_VIEWPORT    = 0x1e1e1e;  // editor
        BG_PANEL       = 0x252526;  // sidebar
        BG_TOOLBAR     = 0x333333;  // controls
        BG_STATUSBAR   = 0x1e1e1e;
        BG_CMDBAR      = 0x2d2d30;  // input strip
        TEXT_PRIMARY    = 0xd4d4d4;
        TEXT_DIM        = 0x858585;
        SELECTION_COLOR = 0xFFD700;
        HOT_ATOM_COLOR  = 0xFF4444;
        TARGET_COLOR    = 0x44FF44;
        BOND_COLOR      = 0xC0C0C0;
    }
}

}  // namespace colors
}  // namespace xyzedit
