#pragma once

#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Slider.H>
#include <FL/Fl_Value_Input.H>

#include <functional>
#include <string>
#include <vector>

namespace xyzedit {

class AppHost;

// Appearance preferences, embedded as a sidebar tab. Each numeric setting is a
// slider paired with an editable value box; changes apply live (on_change) and
// persist with Save. Also a theme + bond-colour chooser.
class PreferencesPanel : public Fl_Group {
public:
    PreferencesPanel(int x, int y, int w, int h, AppHost* host,
                     std::function<void()> on_change,
                     std::function<void(const std::string&)> on_set_theme);

    void retheme();
    void resize(int x, int y, int w, int h) override;

private:
    struct Row {
        Fl_Slider* slider;
        Fl_Value_Input* input;
        double* target;  // settings field or view.font_scale
    };

    AppHost* host_ = nullptr;
    std::function<void()> on_change_;
    std::function<void(const std::string&)> on_set_theme_;

    std::vector<Row> rows_;
    Fl_Choice* theme_ = nullptr;
    Fl_Choice* bond_color_ = nullptr;
    Fl_Choice* outline_color_ = nullptr;
    Fl_Choice* highlight_ = nullptr;
    Fl_Choice* shading_ = nullptr;
    Fl_Check_Button* remote_ = nullptr;  // absent (null) in builds without the fast path

    void add_row(const char* label, double lo, double hi, double* target, double def);
    void apply_all();
    void layout_children();
    static void slider_cb(Fl_Widget*, void* data);
    static void input_cb(Fl_Widget*, void* data);
    static void theme_cb(Fl_Widget*, void* data);
    static void bond_color_cb(Fl_Widget*, void* data);
    static void outline_color_cb(Fl_Widget*, void* data);
    static void highlight_cb(Fl_Widget*, void* data);
    static void shading_cb(Fl_Widget*, void* data);
    static void remote_cb(Fl_Widget*, void* data);
    static void save_cb(Fl_Widget*, void* data);
};

}  // namespace xyzedit
