#include "gui/file_panel.h"

#include "gui/theme.h"

namespace xyzedit {

namespace {
constexpr int PAD = 8;
constexpr int ROW = 26;
constexpr int GAP = 6;
}  // namespace

FilePanel::FilePanel(int x, int y, int w, int h,
                     std::function<void()> on_open,
                     std::function<void()> on_save,
                     std::function<void()> on_save_as,
                     std::function<void()> on_quit)
    : Fl_Group(x, y, w, h),
      on_open_(std::move(on_open)), on_save_(std::move(on_save)),
      on_save_as_(std::move(on_save_as)), on_quit_(std::move(on_quit)) {
    box(FL_FLAT_BOX);
    color(theme::fl_rgb(theme::BG_PANEL));

    auto mk = [&](const char* label, Fl_Callback* cb) {
        auto* b = new Fl_Button(0, 0, 10, ROW, label);
        b->box(FL_RFLAT_BOX);
        b->color(theme::fl_rgb(theme::BG_TOOLBAR));
        b->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
        b->labelsize(12);
        b->callback(cb, this);
        return b;
    };
    open_    = mk("Open...", open_cb);
    save_    = mk("Save", save_cb);
    save_as_ = mk("Save As...", save_as_cb);
    quit_    = mk("Quit", quit_cb);

    end();
    layout_children();
}

void FilePanel::resize(int x, int y, int w, int h) {
    Fl_Group::resize(x, y, w, h);
    layout_children();
}

void FilePanel::layout_children() {
    int gx = x() + PAD, gw = w() - 2 * PAD;
    int cy = y() + PAD;
    open_->resize(gx, cy, gw, ROW);    cy += ROW + GAP;
    save_->resize(gx, cy, gw, ROW);    cy += ROW + GAP;
    save_as_->resize(gx, cy, gw, ROW); cy += ROW + GAP + 8;
    quit_->resize(gx, cy, gw, ROW);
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
