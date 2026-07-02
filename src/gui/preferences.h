#pragma once

#include <FL/Fl_Choice.H>
#include <FL/Fl_Value_Slider.H>
#include <FL/Fl_Window.H>

#include <functional>
#include <string>

namespace xyzedit {

// Appearance preferences: edits settings() live (on_change redraws the viewport),
// switches theme via on_set_theme, and persists with the Save button.
class PreferencesDialog : public Fl_Window {
public:
    PreferencesDialog(std::function<void()> on_change,
                      std::function<void(const std::string&)> on_set_theme);

private:
    std::function<void()> on_change_;
    std::function<void(const std::string&)> on_set_theme_;

    Fl_Value_Slider* atom_ = nullptr;
    Fl_Value_Slider* bond_ = nullptr;
    Fl_Value_Slider* outline_ = nullptr;
    Fl_Value_Slider* fog_ = nullptr;
    Fl_Value_Slider* grad_ = nullptr;
    Fl_Choice* theme_ = nullptr;

    Fl_Value_Slider* add_slider(int y, const char* label, double lo, double hi, double val);
    static void changed_cb(Fl_Widget*, void* data);
    static void theme_cb(Fl_Widget*, void* data);
    static void save_cb(Fl_Widget*, void* data);
    static void close_cb(Fl_Widget*, void* data);
};

}  // namespace xyzedit
