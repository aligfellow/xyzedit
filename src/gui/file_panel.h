#pragma once

#include <FL/Fl_Button.H>
#include <FL/Fl_Group.H>

#include <functional>

namespace xyzedit {

// File panel: Open / Save / Save As buttons (wired to the native file dialogs).
class FilePanel : public Fl_Group {
public:
    FilePanel(int x, int y, int w, int h,
              std::function<void()> on_open,
              std::function<void()> on_save,
              std::function<void()> on_save_as,
              std::function<void()> on_quit);
    void retheme();
    void resize(int x, int y, int w, int h) override;

private:
    std::function<void()> on_open_, on_save_, on_save_as_, on_quit_;
    Fl_Button* open_ = nullptr;
    Fl_Button* save_ = nullptr;
    Fl_Button* save_as_ = nullptr;
    Fl_Button* quit_ = nullptr;

    void layout_children();
    static void open_cb(Fl_Widget*, void* data);
    static void save_cb(Fl_Widget*, void* data);
    static void save_as_cb(Fl_Widget*, void* data);
    static void quit_cb(Fl_Widget*, void* data);
};

}  // namespace xyzedit
