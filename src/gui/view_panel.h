#pragma once

#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Slider.H>
#include <FL/Fl_Value_Input.H>

namespace xyzedit {

class AppHost;

// View panel: toggles for atom numbers / bonds / bond lengths and a rebuild-bonds
// button. Every control dispatches the same shared action as its keypress.
class ViewPanel : public Fl_Group {
public:
    ViewPanel(int x, int y, int w, int h, AppHost* host);
    void retheme();
    void sync();  // refresh checkbox states from the host view
    void resize(int x, int y, int w, int h) override;

private:
    AppHost* host_ = nullptr;
    Fl_Check_Button* numbers_ = nullptr;
    Fl_Check_Button* symbols_ = nullptr;
    Fl_Check_Button* bonds_ = nullptr;
    Fl_Check_Button* lengths_ = nullptr;
    Fl_Button* rebuild_ = nullptr;
    Fl_Slider* font_ = nullptr;
    Fl_Value_Input* font_in_ = nullptr;

    void layout_children();
    static void numbers_cb(Fl_Widget*, void* data);
    static void symbols_cb(Fl_Widget*, void* data);
    static void bonds_cb(Fl_Widget*, void* data);
    static void lengths_cb(Fl_Widget*, void* data);
    static void rebuild_cb(Fl_Widget*, void* data);
    static void font_cb(Fl_Widget*, void* data);
};

}  // namespace xyzedit
