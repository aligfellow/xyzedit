#pragma once

#include <cstdint>
#include <string>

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

// Apply theme: "dark" (default) or "light"
void apply(const std::string& name = "dark");

}  // namespace colors
}  // namespace xyzedit
