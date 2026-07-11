#pragma once

#include <FL/Fl_Box.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Slider.H>

#include "gui/clean_value_input.h"

#include <vector>

namespace xyzedit {

class AppHost;

// Slider + numeric entry for the selected distance / angle / torsion, for users
// who prefer not to type :d/:a/:t. Both apply through the same command path.
// Always visible at the sidebar bottom; dims to an empty state without 2-4 atoms
// selected so the layout never jumps.
class GeometryEditor : public Fl_Group {
public:
    GeometryEditor(int x, int y, int w, int h, AppHost* host);
    void set_target(const std::vector<int>& sel);  // 2..4 atoms; seeds from current geometry
    void retheme();
    void resize(int x, int y, int w, int h) override;

private:
    AppHost* host_ = nullptr;
    std::vector<int> sel_;
    bool valid_ = false;  // 2-4 atoms selected (live) vs dimmed empty state
    Fl_Box* label_ = nullptr;
    Fl_Slider* slider_ = nullptr;
    CleanValueInput* input_ = nullptr;

    void apply(double value);
    void layout_children();
    static void slider_cb(Fl_Widget*, void* data);
    static void input_cb(Fl_Widget*, void* data);
};

}  // namespace xyzedit
