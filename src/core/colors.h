#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace xyzedit {
namespace colors {

// Runtime-mutable theme colors (set by apply())
extern uint32_t BG_VIEWPORT;
extern uint32_t BG_PANEL;
extern uint32_t BG_TOOLBAR;
extern uint32_t BG_STATUSBAR;
extern uint32_t BG_CMDBAR;    // command bar - faded, distinct from viewport & sidebar
extern uint32_t TEXT_PRIMARY;
extern uint32_t TEXT_DIM;
extern uint32_t SELECTION_COLOR;
extern uint32_t HOT_ATOM_COLOR;
extern uint32_t TARGET_COLOR;
extern uint32_t BOND_COLOR;

// Load custom base16 palettes from ~/.config/xyzedit/themes/*.theme (16 hex lines
// base00..base0F). Call once at startup before listing/applying.
void load_custom_themes();

// All available theme names (built-in + custom), sorted; built-ins first.
std::vector<std::string> list_themes();

// Combined last-modified stamp of the appearance override files (themes/*.theme and
// the elements file). Changes when any is edited/added/removed; poll it to live-reload.
long long appearance_mtime();

// Apply a theme by name (built-in or custom). Unknown name falls back to "dark".
void apply(const std::string& name = "dark");

// Subtly restyle a CPK atom colour toward the active theme: keep its hue (element
// identity) but grade saturation toward the theme's accent level. Near-greys pass
// through unchanged. Used only when Preferences → Atom colours = "themed".
uint32_t themed_atom(uint32_t rgb);

}  // namespace colors
}  // namespace xyzedit
