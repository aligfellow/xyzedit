#pragma once

#include <FL/Fl_Button.H>
#include <FL/Fl_Flex.H>

#include <functional>

namespace xyzedit {

// File panel: Open / Save / Save As / Quit, laid out by Fl_Flex.
class FilePanel : public Fl_Flex {
public:
    FilePanel(int x, int y, int w, int h,
              std::function<void()> on_open,
              std::function<void()> on_save,
              std::function<void()> on_save_as,
              std::function<void()> on_quit);
    void retheme();

private:
    std::function<void()> on_open_, on_save_, on_save_as_, on_quit_;
    Fl_Button* open_ = nullptr;
    Fl_Button* save_ = nullptr;
    Fl_Button* save_as_ = nullptr;
    Fl_Button* quit_ = nullptr;

    static void open_cb(Fl_Widget*, void* data);
    static void save_cb(Fl_Widget*, void* data);
    static void save_as_cb(Fl_Widget*, void* data);
    static void quit_cb(Fl_Widget*, void* data);
};

}  // namespace xyzedit
