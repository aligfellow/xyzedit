#pragma once

#include <cstdint>
#include <string>

namespace xyzedit {

// User-tweakable appearance settings (persisted to the config file). These are
// deliberately separate from the CPK atom palette and the base16 chrome theme.
struct RenderSettings {
    double atom_scale = 1.25;        // multiplies the VDW-derived atom radius
    double bond_width = 3.0;         // bond line width, px
    double outline_width = 1.75;     // atom outline width, px
    double fog_strength = 1.2;       // depth fog, 0 = off .. ~2 = strong
    double gradient_strength = 0.2;  // shading intensity (highlight<->shadow spread); 0 = flat
    int atom_shading = 3;            // 0 flat, 1 simple, 2 simple+fast-drag, 3 full+fast-drag, 4 full
    uint32_t bond_color = 0x808080;  // 0xRRGGBB bond colour (grey by default)
    uint32_t outline_color = 0x000000;  // 0xRRGGBB atom outline disc colour (black by default)
    int highlight_slot = 0x0A;       // base16 accent slot for the selection highlight (8..14)
    double atom_theme = 0.75;        // CPK grade toward the theme: 0 = off (CPK) .. 1 = full
    std::string theme = "dark";      // base16 chrome theme name (built-in or custom)
    int opt_threads = 4;             // xTB OpenMP threads (OMP_NUM_THREADS); :o n=N overrides
    // Viewport raw-X11 fast path for SSH X-forwarding (FLTK/Linux only): draws the
    // scene with core XFillArc/XDrawLine instead of cairo (which tessellates every
    // shape into RENDER trapezoids, ~20x the wire bytes). Costs only antialiasing.
    bool remote_render = false;
};

// The single global settings instance (read by build_scene and the frontends).
RenderSettings& settings();

// Cross-platform config file path:
//   Linux:   $XDG_CONFIG_HOME/xyzedit/config  or  ~/.config/xyzedit/config
//   macOS:   ~/.config/xyzedit/config          (kept consistent with Linux)
//   Windows: %APPDATA%\xyzedit\config
std::string config_file_path();

// The xyzedit config directory (~/.config/xyzedit, $XDG_CONFIG_HOME, or %APPDATA%).
std::string config_dir();

// Load the config file into settings() (missing file / keys keep defaults).
void load_settings();

// Write settings() to the config file (creating the directory if needed).
void save_settings();

}  // namespace xyzedit
