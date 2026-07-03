#pragma once

#include <FL/Fl_Value_Input.H>

#include <cstdio>

namespace xyzedit {

// A value box that displays a fixed number of decimals (default 2) rather than
// FLTK's float-noise default, while still accepting finer typed input. Set `dp`
// for more precision (e.g. 3 for geometry). Commit on Enter/focus-out.
class CleanValueInput : public Fl_Value_Input {
public:
    int dp = 2;
    CleanValueInput(int x, int y, int w, int h) : Fl_Value_Input(x, y, w, h) {}

    int format(char* buf) override {
        char fmt[8];
        snprintf(fmt, sizeof(fmt), "%%.%df", dp);
        return snprintf(buf, 128, fmt, value());
    }

    // Re-render the text at `dp` even when the value didn't change (FLTK skips
    // value_damage() then, leaving a freshly-typed 3-5 dp entry showing as-is).
    void refresh() {
        char buf[128];
        format(buf);
        input.value(buf);
    }
};

}  // namespace xyzedit
