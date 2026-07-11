#include "gui/view_panel.h"

#include "core/app_host.h"
#include "core/keymap.h"
#include "gui/clean_choice.h"
#include "gui/clean_slider.h"
#include "gui/theme.h"

namespace xyzedit {

namespace {
constexpr int PAD = 8;
constexpr int ROW = 24;
constexpr int GAP = 4;
}  // namespace

ViewPanel::ViewPanel(int x, int y, int w, int h, AppHost* host)
    : Fl_Group(x, y, w, h), host_(host) {
    box(FL_FLAT_BOX);
    color(theme::fl_rgb(theme::BG_PANEL));

    auto mk_check = [&](const char* label, Fl_Callback* cb) {
        auto* c = new Fl_Check_Button(0, 0, 10, ROW, label);
        c->box(FL_FLAT_BOX);
        c->color(theme::fl_rgb(theme::BG_PANEL));
        c->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
        c->labelsize(12);
        c->callback(cb, this);
        return c;
    };
    numbers_ = mk_check("Atom numbers", numbers_cb);
    symbols_ = mk_check("Atom symbols", symbols_cb);
    bonds_   = mk_check("Bonds", bonds_cb);
    lengths_ = mk_check("Bond lengths", lengths_cb);

    rebuild_ = new Fl_Button(0, 0, 10, ROW, "Rebuild bonds");
    rebuild_->box(FL_RFLAT_BOX);
    rebuild_->color(theme::fl_rgb(theme::BG_TOOLBAR));
    rebuild_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    rebuild_->labelsize(11);
    rebuild_->callback(rebuild_cb, this);

    auto* fs = new CleanSlider(0, 0, 10, ROW);
    fs->copy_label("Font size");
    fs->default_value = 1.0;
    fs->align(FL_ALIGN_TOP_LEFT);
    fs->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    fs->labelsize(11);
    fs->bounds(0.4, 4.0);
    fs->value(host_->get_view().font_scale);
    fs->callback(font_cb, this);
    font_ = fs;

    font_in_ = new Fl_Value_Input(0, 0, 10, ROW);
    font_in_->box(FL_RFLAT_BOX);
    font_in_->color(theme::fl_rgb(theme::BG_VIEWPORT));
    font_in_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    font_in_->textsize(11);
    font_in_->bounds(0.4, 4.0);
    font_in_->value(host_->get_view().font_scale);
    font_in_->callback(font_cb, this);

    end();
    layout_children();
    sync();
}

void ViewPanel::resize(int x, int y, int w, int h) {
    Fl_Group::resize(x, y, w, h);
    layout_children();
}

void ViewPanel::layout_children() {
    int gx = x() + PAD, gw = w() - 2 * PAD;
    int cy = y() + PAD;
    numbers_->resize(gx, cy, gw, ROW); cy += ROW + GAP;
    symbols_->resize(gx, cy, gw, ROW); cy += ROW + GAP;
    bonds_->resize(gx, cy, gw, ROW);   cy += ROW + GAP;
    lengths_->resize(gx, cy, gw, ROW); cy += ROW + GAP + 6;
    rebuild_->resize(gx, cy, gw, ROW); cy += ROW + GAP + 12;
    font_->resize(gx, cy + 15, gw - 50, ROW);
    font_in_->resize(gx + gw - 46, cy + 15, 46, ROW);
}

void ViewPanel::sync() {
    if (!host_) return;
    const ViewState& v = host_->get_view();
    numbers_->value(v.show_numbers ? 1 : 0);
    symbols_->value(v.show_symbols ? 1 : 0);
    bonds_->value(v.show_bonds ? 1 : 0);
    lengths_->value(v.show_lengths ? 1 : 0);
    font_->value(v.font_scale);
    font_in_->value(v.font_scale);
}

void ViewPanel::font_cb(Fl_Widget* w, void* data) {
    auto* p = static_cast<ViewPanel*>(data);
    double val = (w == p->font_) ? p->font_->value() : p->font_in_->value();
    p->host_->get_view().font_scale = val;
    p->font_->value(val);
    p->font_in_->value(val);
    p->host_->redraw();
}

void ViewPanel::numbers_cb(Fl_Widget*, void* data) {
    auto* p = static_cast<ViewPanel*>(data);
    p->host_->dispatch_action(InputAction::ToggleNumbers);
    p->sync();
}
void ViewPanel::symbols_cb(Fl_Widget*, void* data) {
    auto* p = static_cast<ViewPanel*>(data);
    p->host_->dispatch_action(InputAction::ToggleSymbols);
    p->sync();
}
void ViewPanel::bonds_cb(Fl_Widget*, void* data) {
    auto* p = static_cast<ViewPanel*>(data);
    p->host_->dispatch_action(InputAction::ToggleBonds);
    p->sync();
}
void ViewPanel::lengths_cb(Fl_Widget*, void* data) {
    auto* p = static_cast<ViewPanel*>(data);
    p->host_->dispatch_action(InputAction::ToggleLengths);
    p->sync();
}
void ViewPanel::rebuild_cb(Fl_Widget*, void* data) {
    static_cast<ViewPanel*>(data)->host_->execute_command(":bonds");
}

void ViewPanel::retheme() {
    color(theme::fl_rgb(theme::BG_PANEL));
    for (Fl_Check_Button* c : {numbers_, symbols_, bonds_, lengths_}) {
        c->color(theme::fl_rgb(theme::BG_PANEL));
        c->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    }
    rebuild_->color(theme::fl_rgb(theme::BG_TOOLBAR));
    rebuild_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    font_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    font_in_->color(theme::fl_rgb(theme::BG_VIEWPORT));
    font_in_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    redraw();
}

}  // namespace xyzedit
