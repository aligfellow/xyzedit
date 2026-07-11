#pragma once

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <cstdint>
#include <map>
#include <string>

namespace xyzedit {

class X11Window {
public:
    X11Window();
    ~X11Window();

    bool open(int w, int h, const char* title);
    void close();
    void resize(int w, int h);

    unsigned long rgb(uint8_t r, uint8_t g, uint8_t b);
    unsigned long rgb(uint32_t hex);

    void swap();                            // copy the whole back buffer to the window
    void swap(int x, int y, int w, int h);  // copy only the given region

    Display* dpy() const { return dpy_; }
    Window win() const { return win_; }
    Pixmap buf() const { return buf_; }
    GC gc() const { return gc_; }
    int width() const { return w_; }
    int height() const { return h_; }

    // Font - cached, never reloads same size
    void set_font(int size, bool bold = false);
    int text_width(const char* s, int len);
    int font_height() const;
    int font_ascent() const;

private:
    Display* dpy_ = nullptr;
    Window win_ = 0;
    Pixmap buf_ = 0;
    GC gc_ = nullptr;
    int w_ = 0, h_ = 0;

    // Font cache: key = (size << 1) | bold
    std::map<int, XFontStruct*> font_cache_;
    XFontStruct* font_ = nullptr;
    int font_key_ = -1;
};

}  // namespace xyzedit
