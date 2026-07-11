#include "x11/window.h"

#include <cstdio>
#include <cstdlib>

namespace xyzedit {

X11Window::X11Window() = default;

X11Window::~X11Window() { close(); }

bool X11Window::open(int w, int h, const char* title) {
    dpy_ = XOpenDisplay(nullptr);
    if (!dpy_) return false;

    int screen = DefaultScreen(dpy_);
    win_ = XCreateSimpleWindow(dpy_, RootWindow(dpy_, screen),
                               0, 0, w, h, 0,
                               BlackPixel(dpy_, screen),
                               BlackPixel(dpy_, screen));
    XStoreName(dpy_, win_, title);
    XSelectInput(dpy_, win_,
                 ExposureMask | KeyPressMask | ButtonPressMask |
                 ButtonReleaseMask | PointerMotionMask | StructureNotifyMask);
    XMapWindow(dpy_, win_);

    gc_ = XCreateGC(dpy_, win_, 0, nullptr);
    w_ = w;
    h_ = h;
    buf_ = XCreatePixmap(dpy_, win_, w, h, DefaultDepth(dpy_, screen));

    set_font(12);
    return true;
}

void X11Window::close() {
    for (auto& [k, f] : font_cache_) XFreeFont(dpy_, f);
    font_cache_.clear();
    font_ = nullptr;
    if (buf_) { XFreePixmap(dpy_, buf_); buf_ = 0; }
    if (gc_) { XFreeGC(dpy_, gc_); gc_ = nullptr; }
    if (win_) { XDestroyWindow(dpy_, win_); win_ = 0; }
    if (dpy_) { XCloseDisplay(dpy_); dpy_ = nullptr; }
}

void X11Window::resize(int w, int h) {
    if (w == w_ && h == h_) return;
    w_ = w; h_ = h;
    if (buf_) XFreePixmap(dpy_, buf_);
    buf_ = XCreatePixmap(dpy_, win_, w, h, DefaultDepth(dpy_, DefaultScreen(dpy_)));
}

unsigned long X11Window::rgb(uint8_t r, uint8_t g, uint8_t b) {
    return (static_cast<unsigned long>(r) << 16) |
           (static_cast<unsigned long>(g) << 8) |
           static_cast<unsigned long>(b);
}

unsigned long X11Window::rgb(uint32_t hex) {
    return rgb((hex >> 16) & 0xFF, (hex >> 8) & 0xFF, hex & 0xFF);
}

void X11Window::swap() {
    XCopyArea(dpy_, buf_, win_, gc_, 0, 0, w_, h_, 0, 0);
    XFlush(dpy_);
}

void X11Window::swap(int x, int y, int w, int h) {
    XCopyArea(dpy_, buf_, win_, gc_, x, y, w, h, x, y);
    XFlush(dpy_);
}

void X11Window::set_font(int size, bool bold) {
    int key = (size << 1) | (bold ? 1 : 0);
    if (key == font_key_) return;  // already active - no-op
    font_key_ = key;

    auto it = font_cache_.find(key);
    if (it != font_cache_.end()) {
        font_ = it->second;
        XSetFont(dpy_, gc_, font_->fid);
        return;
    }

    // Load new font
    const char* weight = bold ? "bold" : "medium";
    char pattern[80];
    snprintf(pattern, sizeof(pattern),
             "-*-courier-%s-r-*-*-%d-*-*-*-*-*-*-*", weight, size);
    XFontStruct* f = XLoadQueryFont(dpy_, pattern);
    if (!f) {
        snprintf(pattern, sizeof(pattern),
                 "-*-fixed-%s-r-*-*-%d-*-*-*-*-*-*-*", weight, size);
        f = XLoadQueryFont(dpy_, pattern);
    }
    if (!f) f = XLoadQueryFont(dpy_, "fixed");
    if (f) {
        font_cache_[key] = f;
        font_ = f;
        XSetFont(dpy_, gc_, font_->fid);
    }
}

int X11Window::text_width(const char* s, int len) {
    if (!font_) return len * 6;
    return XTextWidth(font_, s, len);
}

int X11Window::font_height() const {
    if (!font_) return 12;
    return font_->ascent + font_->descent;
}

int X11Window::font_ascent() const {
    if (!font_) return 10;
    return font_->ascent;
}

}  // namespace xyzedit
