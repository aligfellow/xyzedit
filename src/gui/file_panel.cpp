#include "gui/file_panel.h"

#include <FL/Fl_Box.H>

#include "gui/theme.h"

namespace xyzedit {

FilePanel::FilePanel(int x, int y, int w, int h,
                     std::function<void()> on_open,
                     std::function<void()> on_save,
                     std::function<void()> on_save_as,
                     std::function<void()> on_quit)
    : Fl_Flex(x, y, w, h, Fl_Flex::VERTICAL),
      on_open_(std::move(on_open)), on_save_(std::move(on_save)),
      on_save_as_(std::move(on_save_as)), on_quit_(std::move(on_quit)) {
    box(FL_FLAT_BOX);
    color(theme::fl_rgb(theme::BG_PANEL));
    margin(8);
    gap(6);

    auto mk = [&](const char* label, Fl_Callback* cb) {
        auto* b = new Fl_Button(0, 0, 0, 0, label);
        b->box(FL_RFLAT_BOX);
        b->color(theme::fl_rgb(theme::BG_TOOLBAR));
        b->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
        b->labelsize(12);
        b->callback(cb, this);
        fixed(b, 26);
        return b;
    };
    open_    = mk("Open...", open_cb);
    save_    = mk("Save", save_cb);
    save_as_ = mk("Save As...", save_as_cb);
    quit_    = mk("Quit", quit_cb);

    (void)new Fl_Box(0, 0, 0, 0);  // stretchy spacer keeps the buttons at the top
    end();
}

void FilePanel::open_cb(Fl_Widget*, void* data) {
    auto* p = static_cast<FilePanel*>(data);
    if (p->on_open_) p->on_open_();
}
void FilePanel::save_cb(Fl_Widget*, void* data) {
    auto* p = static_cast<FilePanel*>(data);
    if (p->on_save_) p->on_save_();
}
void FilePanel::save_as_cb(Fl_Widget*, void* data) {
    auto* p = static_cast<FilePanel*>(data);
    if (p->on_save_as_) p->on_save_as_();
}
void FilePanel::quit_cb(Fl_Widget*, void* data) {
    auto* p = static_cast<FilePanel*>(data);
    if (p->on_quit_) p->on_quit_();
}

void FilePanel::retheme() {
    color(theme::fl_rgb(theme::BG_PANEL));
    for (Fl_Button* b : {open_, save_, save_as_, quit_}) {
        b->color(theme::fl_rgb(theme::BG_TOOLBAR));
        b->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    }
    redraw();
}

}  // namespace xyzedit
