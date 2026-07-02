#pragma once

#include <FL/Fl_Box.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Grid.H>
#include <FL/Fl_Slider.H>
#include <FL/Fl_Value_Input.H>

#include <functional>
#include <string>
#include <vector>

namespace xyzedit {

class AppHost;

// Appearance preferences as an Fl_Grid: label / slider / value per row, plus
// theme + bond-colour choosers and Save. The grid handles all responsive sizing.
class PreferencesPanel : public Fl_Grid {
public:
    PreferencesPanel(int x, int y, int w, int h, AppHost* host,
                     std::function<void()> on_change,
                     std::function<void(const std::string&)> on_set_theme);
    void retheme();

private:
    struct Row {
        Fl_Slider* slider;
        Fl_Value_Input* input;
        double* target;
    };

    AppHost* host_ = nullptr;
    std::function<void()> on_change_;
    std::function<void(const std::string&)> on_set_theme_;

    std::vector<Row> rows_;
    std::vector<Fl_Box*> labels_;
    Fl_Choice* theme_ = nullptr;
    Fl_Choice* bond_color_ = nullptr;

    void add_row(int row, const char* label, double lo, double hi, double* target, double def);
    void apply_all();
    static void slider_cb(Fl_Widget*, void* data);
    static void input_cb(Fl_Widget*, void* data);
    static void theme_cb(Fl_Widget*, void* data);
    static void bond_color_cb(Fl_Widget*, void* data);
    static void save_cb(Fl_Widget*, void* data);
};

}  // namespace xyzedit
