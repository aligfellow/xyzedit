#pragma once

#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Spinner.H>

namespace xyzedit {

class AppHost;

// Optimise panel: method + level choosers and a Run button that dispatches :o.
// With a selection it optimises those atoms; otherwise it optimises all.
class OptimisePanel : public Fl_Group {
public:
    OptimisePanel(int x, int y, int w, int h, AppHost* host);
    void retheme();
    void resize(int x, int y, int w, int h) override;

private:
    AppHost* host_ = nullptr;
    Fl_Choice* method_ = nullptr;
    Fl_Choice* level_ = nullptr;
    Fl_Spinner* cores_ = nullptr;
    Fl_Button* run_ = nullptr;
    Fl_Box* hint_ = nullptr;

    void layout_children();
    static void run_cb(Fl_Widget*, void* data);
    static void cores_cb(Fl_Widget*, void* data);
};

}  // namespace xyzedit
