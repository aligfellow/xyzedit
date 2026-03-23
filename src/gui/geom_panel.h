#pragma once

#include <FL/Fl_Box.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Slider.H>
#include <FL/Fl_Value_Input.H>

#include <functional>
#include <vector>

#include "core/molecule.h"

namespace xyzedit {

class GeomPanel : public Fl_Group {
public:
    GeomPanel(int x, int y, int w, int h);

    // Update panel based on current selection and molecule state.
    // Call whenever selection changes.
    void update(const Molecule& mol, const std::vector<int>& selection);

    // Callbacks: called when user drags slider or enters value.
    // Args are atom indices + new value.
    std::function<void(int, int, double)> on_distance;
    std::function<void(int, int, int, double)> on_angle;
    std::function<void(int, int, int, int, double)> on_torsion;

    // Called once when user starts dragging (for undo push)
    std::function<void()> on_drag_start;

private:
    Fl_Box* title_;
    Fl_Box* hint_;

    // Distance controls
    Fl_Group* dist_group_;
    Fl_Box* dist_label_;
    Fl_Slider* dist_slider_;
    Fl_Value_Input* dist_input_;

    // Angle controls
    Fl_Group* ang_group_;
    Fl_Box* ang_label_;
    Fl_Slider* ang_slider_;
    Fl_Value_Input* ang_input_;

    // Torsion controls
    Fl_Group* tor_group_;
    Fl_Box* tor_label_;
    Fl_Slider* tor_slider_;
    Fl_Value_Input* tor_input_;

    // Ring warning
    Fl_Box* ring_warn_;

    // Current selection (cached for callbacks)
    std::vector<int> sel_;
    bool dragging_ = false;

    void hide_all();

    static void dist_slider_cb(Fl_Widget* w, void* data);
    static void dist_input_cb(Fl_Widget* w, void* data);
    static void ang_slider_cb(Fl_Widget* w, void* data);
    static void ang_input_cb(Fl_Widget* w, void* data);
    static void tor_slider_cb(Fl_Widget* w, void* data);
    static void tor_input_cb(Fl_Widget* w, void* data);
};

}  // namespace xyzedit
