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
    if (name == "light") {
        BG_VIEWPORT    = 0xf5f5f0;
        BG_PANEL       = 0xe8e8e3;
        BG_TOOLBAR     = 0xd8d8d3;
        BG_STATUSBAR   = 0xd0d0cb;
        BG_CMDBAR      = 0xd7d9de;
        TEXT_PRIMARY    = 0x1a1a1a;
        TEXT_DIM        = 0x666666;
        SELECTION_COLOR = 0xCC8800;
        HOT_ATOM_COLOR  = 0xCC0000;
        TARGET_COLOR    = 0x008800;
        BOND_COLOR      = 0x333333;
    } else {
        BG_VIEWPORT    = 0x1e1e1e;
        BG_PANEL       = 0x2a2a2a;
        BG_TOOLBAR     = 0x444444;
        BG_STATUSBAR   = 0x1e1e1e;
        BG_CMDBAR      = 0x2f3138;
        TEXT_PRIMARY    = 0xf0f0f0;
        TEXT_DIM        = 0x999999;
        SELECTION_COLOR = 0xFFD700;
        HOT_ATOM_COLOR  = 0xFF4444;
        TARGET_COLOR    = 0x44FF44;
        BOND_COLOR      = 0xC0C0C0;
    }
}

}  // namespace colors
}  // namespace xyzedit
