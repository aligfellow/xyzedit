#pragma once

#include "core/render.h"
#include "x11/window.h"

namespace xyzedit {

struct Rect { int x, y, w, h; };

// Draw a RenderScene into a region of the X11 window's backbuffer.
void draw_scene(X11Window& win, const RenderScene& scene, const Rect& region,
                uint32_t bg_color);

// Draw the command/status bar.
void draw_cmdbar(X11Window& win, const Rect& region, uint32_t bg_color,
                 const std::string& left, const std::string& right,
                 bool is_warning);

}  // namespace xyzedit
