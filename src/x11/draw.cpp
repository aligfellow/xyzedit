#include "x11/draw.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "core/colors.h"
#include "core/settings.h"

namespace xyzedit {

void draw_scene(X11Window& win, const RenderScene& scene, const Rect& region,
                uint32_t bg_color) {
    Display* d = win.dpy();
    Pixmap buf = win.buf();
    GC gc = win.gc();

    // Clear background
    XSetForeground(d, gc, win.rgb(bg_color));
    XFillRectangle(d, buf, gc, region.x, region.y, region.w, region.h);

    // Clip to region
    XRectangle clip = {static_cast<short>(region.x), static_cast<short>(region.y),
                       static_cast<unsigned short>(region.w),
                       static_cast<unsigned short>(region.h)};
    XSetClipRectangles(d, gc, 0, 0, &clip, 1, Unsorted);

    // Fills and text ignore GC line attributes, and every bond shares one width —
    // one XSetLineAttributes covers the whole scene (toggling it on each bond<->atom
    // z-transition cost thousands of GC changes per frame on large molecules).
    if (!scene.bonds.empty())
        XSetLineAttributes(d, gc, scene.bonds[0].width, LineSolid, CapRound, JoinRound);

    // Skip repeat XSetForeground for consecutive same-colour ops (helps most with
    // fog off, where all bonds share one colour).
    unsigned long cur_fg = 0;
    bool fg_valid = false;
    auto set_fg = [&](unsigned long v) {
        if (fg_valid && v == cur_fg) return;
        XSetForeground(d, gc, v);
        cur_fg = v;
        fg_valid = true;
    };

    // Draw bonds and atoms interleaved by z-depth (painter's algorithm)
    for (auto& cmd : scene.draw_order) {
        if (cmd.type == DrawCommand::BOND) {
            auto& b = scene.bonds[cmd.index];
            set_fg(win.rgb(b.r, b.g, b.b));
            XDrawLine(d, buf, gc, static_cast<int>(b.x1), static_cast<int>(b.y1),
                      static_cast<int>(b.x2), static_cast<int>(b.y2));
        } else {
            auto& a = scene.atoms[cmd.index];
            int r = static_cast<int>(a.radius);
            int x = static_cast<int>(a.sx) - r;
            int y = static_cast<int>(a.sy) - r;
            int sz = r * 2;

            // Outline / selection halo: a disc under the atom fill (cheap XFillArc,
            // not a wide-arc stroke). Selected atoms colour it (gold, red for the hot
            // atom) and widen it; others get the outline colour (none at width 0).
            // Same approach/size/colours (base16) as the FLTK build.
            double disc_extra = scene.outline_px;
            uint32_t disc_rgb = settings().outline_color;
            if (a.ring_type > 0) {
                disc_rgb = (a.ring_type == 2) ? colors::HOT_ATOM_COLOR : colors::SELECTION_COLOR;
                disc_extra = std::max(scene.outline_px, 1.5 * scene.outline_unit_px);
            }
            if (disc_extra >= 0.5) {
                int orr = r + static_cast<int>(disc_extra + 0.5);
                set_fg(win.rgb(disc_rgb));
                XFillArc(d, buf, gc, static_cast<int>(a.sx) - orr, static_cast<int>(a.sy) - orr,
                         orr * 2, orr * 2, 0, 360 * 64);
            }

            // Filled circle
            set_fg(win.rgb(a.r, a.g, a.b));
            XFillArc(d, buf, gc, x, y, sz, sz, 0, 360 * 64);

            // Atom index label
            if (!a.label.empty()) {
                win.set_font(a.label_size, true);
                set_fg(win.rgb(a.lr, a.lg, a.lb));
                int tw = win.text_width(a.label.c_str(), static_cast<int>(a.label.size()));
                int th = win.font_ascent();
                XDrawString(d, buf, gc,
                            static_cast<int>(a.sx - tw / 2),
                            static_cast<int>(a.sy + th / 3),
                            a.label.c_str(), static_cast<int>(a.label.size()));
            }
        }
    }
    if (!scene.bonds.empty()) {
        XSetLineAttributes(d, gc, 1, LineSolid, CapButt, JoinMiter);
    }

    // Draw bond length labels (separate pass - between atoms, Z-order less critical)
    for (auto& l : scene.labels) {
        win.set_font(l.font_size, false);
        set_fg(win.rgb(l.r, l.g, l.b));
        int tw = win.text_width(l.text.c_str(), static_cast<int>(l.text.size()));
        int th = win.font_ascent();
        XDrawString(d, buf, gc,
                    static_cast<int>(l.sx - tw / 2),
                    static_cast<int>(l.sy + th / 3),
                    l.text.c_str(), static_cast<int>(l.text.size()));
    }

    // Reset clip
    XSetClipMask(d, gc, None);
}

void draw_cmdbar(X11Window& win, const Rect& region, uint32_t bg_color,
                 const std::string& left, const std::string& right,
                 bool is_warning) {
    Display* d = win.dpy();
    Pixmap buf = win.buf();
    GC gc = win.gc();

    XSetForeground(d, gc, win.rgb(bg_color));
    XFillRectangle(d, buf, gc, region.x, region.y, region.w, region.h);

    win.set_font(18);
    int asc = win.font_ascent();
    int ty = region.y + asc + 4;

    // Left text - contrast against bg
    unsigned char bgr = (bg_color >> 16) & 0xFF;
    unsigned char bgg = (bg_color >> 8) & 0xFF;
    unsigned char bgb = bg_color & 0xFF;
    double lum = 0.299 * bgr + 0.587 * bgg + 0.114 * bgb;
    unsigned long text_col = (lum > 140) ? win.rgb(0x1a, 0x1a, 0x1a)
                                         : win.rgb(0xe0, 0xe0, 0xe0);
    XSetForeground(d, gc, is_warning ? win.rgb(0xFF, 0x44, 0x44) : text_col);
    if (!left.empty())
        XDrawString(d, buf, gc, region.x + 4, ty,
                    left.c_str(), static_cast<int>(left.size()));

    // Right text (dim)
    if (!right.empty()) {
        int rw = win.text_width(right.c_str(), static_cast<int>(right.size()));
        unsigned long dim_col = (lum > 140) ? win.rgb(0x55, 0x55, 0x55)
                                              : win.rgb(0x80, 0x80, 0x80);
        XSetForeground(d, gc, dim_col);
        XDrawString(d, buf, gc, region.x + region.w - rw - 4, ty,
                    right.c_str(), static_cast<int>(right.size()));
    }
}

}  // namespace xyzedit
