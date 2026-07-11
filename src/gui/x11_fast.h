#pragma once

#include <FL/platform.H>

// Raw-X11 viewport fast path for SSH X-forwarding: only with the cairo-on-X11
// FLTK build (Linux) and cairo headers found at build time (XYZEDIT_CAIRO_XLIB
// from CMake). Where this is undefined (macOS/Cocoa, non-cairo FLTK) the
// feature — including its Preferences checkbox — does not exist.
#if defined(XYZEDIT_CAIRO_XLIB) && defined(FLTK_USE_X11) && defined(FLTK_USE_CAIRO)
#  define XYZEDIT_X11_FAST 1
#endif
