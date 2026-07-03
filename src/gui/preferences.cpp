#include "gui/preferences.h"

#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>

#include <algorithm>

#include "core/app_host.h"
#include "core/settings.h"
#include "gui/clean_choice.h"
#include "gui/clean_slider.h"
#include "gui/theme.h"

namespace xyzedit {

namespace {
constexpr int PAD = 8;
constexpr int LBL = 15;
constexpr int ROWH = 20;
constexpr int GAP = 8;
constexpr int IN_W = 46;    // value box width
constexpr int MAX_W = 240;  // cap the control width; extra space becomes margin

struct BondPreset { const char* label; uint32_t rgb; };
constexpr BondPreset kBondPresets[] = {
    {"light grey", 0xC0C0C0}, {"grey", 0x808080}, {"dark grey", 0x606060},
    {"white", 0xFFFFFF}, {"black", 0x303030}, {"steel", 0x4A6A8A},
};
}  // namespace

void PreferencesPanel::add_row(const char* label, double lo, double hi, double* target, double def) {
    auto* s = new CleanSlider(0, 0, 10, ROWH);
    s->copy_label(label);
    s->default_value = def;
    s->align(FL_ALIGN_TOP_LEFT);
    s->labelcolor(theme::fl_rgb(theme::TEXT_DIM));
    s->labelsize(11);
    s->bounds(lo, hi);
    s->value(*target);
    s->callback(slider_cb, this);

    auto* in = new Fl_Value_Input(0, 0, 10, ROWH);
    in->box(FL_RFLAT_BOX);
    in->color(theme::fl_rgb(theme::BG_VIEWPORT));
    in->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    in->textsize(11);
    in->bounds(lo, hi);
    in->value(*target);
    in->callback(input_cb, this);

    rows_.push_back({s, in, target});
}

PreferencesPanel::PreferencesPanel(int x, int y, int w, int h, AppHost* host,
                                   std::function<void()> on_change,
                                   std::function<void(const std::string&)> on_set_theme)
    : Fl_Group(x, y, w, h), host_(host),
      on_change_(std::move(on_change)), on_set_theme_(std::move(on_set_theme)) {
    box(FL_FLAT_BOX);
    color(theme::fl_rgb(theme::BG_PANEL));

    RenderSettings& s = settings();
    RenderSettings d;  // defaults, for the tick marks
    add_row("Atom size",     0.3, 3.0, &s.atom_scale,        d.atom_scale);
    add_row("Bond width",    1.0, 6.0, &s.bond_width,        d.bond_width);
    add_row("Outline width", 0.0, 4.0, &s.outline_width,     d.outline_width);
    add_row("Fog",           0.0, 2.0, &s.fog_strength,      d.fog_strength);
    add_row("Gradient",      0.0, 1.5, &s.gradient_strength, d.gradient_strength);

    auto mk_choice = [&](const char* label) {
        auto* c = new CleanChoice(0, 0, 10, ROWH, label);
        c->align(FL_ALIGN_TOP_LEFT);
        c->box(FL_RFLAT_BOX);
        c->color(theme::fl_rgb(theme::BG_VIEWPORT));
        c->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
        c->labelcolor(theme::fl_rgb(theme::TEXT_DIM));
        c->labelsize(11);
        return c;
    };
    theme_ = mk_choice("Theme");
    theme_->add("dark");
    theme_->add("light");
    theme_->value(s.theme == "light" ? 1 : 0);
    theme_->callback(theme_cb, this);

    bond_color_ = mk_choice("Bond colour");
    int bsel = 0;
    for (int i = 0; i < static_cast<int>(sizeof(kBondPresets) / sizeof(kBondPresets[0])); ++i) {
        bond_color_->add(kBondPresets[i].label);
        if (kBondPresets[i].rgb == s.bond_color) bsel = i;
    }
    bond_color_->value(bsel);
    bond_color_->callback(bond_color_cb, this);

    // Cel-shade detail (fewer bands = cheaper over SSH). The Gradient slider sets
    // the shading intensity. Options are ordered to match atom_shading (0/1/2).
    shading_ = mk_choice("Shading");
    shading_->add("flat");            // 0
    shading_->add("simple");          // 1
    shading_->add("full, ease drag"); // 2 — drops a band while dragging (snappier)
    shading_->add("full, steady");    // 3 — constant detail, no drag ease
    shading_->value(std::clamp(s.atom_shading, 0, 3));
    shading_->callback(shading_cb, this);

    auto* save = new Fl_Button(0, 0, 10, 24, "Save to config");
    save->box(FL_RFLAT_BOX);
    save->color(theme::fl_rgb(theme::BG_TOOLBAR));
    save->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    save->labelsize(11);
    save->callback(save_cb, this);

    end();
    layout_children();
}

void PreferencesPanel::resize(int x, int y, int w, int h) {
    Fl_Group::resize(x, y, w, h);
    layout_children();
}

void PreferencesPanel::layout_children() {
    // Cap the control width and centre it; compress the vertical step when the
    // panel is short so everything stays visible.
    int cw = std::min(w() - 2 * PAD, MAX_W);
    int gx = x() + (w() - cw) / 2;
    int items = static_cast<int>(rows_.size()) + 3;  // sliders + theme + bond colour + shading
    int save_h = 22;
    int avail = h() - 2 * PAD - save_h - 4;
    int step = std::clamp(avail / std::max(items, 1), LBL + 14, LBL + ROWH + GAP);

    int cy = y() + PAD;
    for (const Row& r : rows_) {
        int ch = step - LBL - 3;
        r.slider->resize(gx, cy + LBL, cw - IN_W - 4, ch);
        r.input->resize(gx + cw - IN_W, cy + LBL, IN_W, ch);
        cy += step;
    }
    theme_->resize(gx, cy + LBL, cw, step - LBL - 3);      cy += step;
    bond_color_->resize(gx, cy + LBL, cw, step - LBL - 3); cy += step;
    shading_->resize(gx, cy + LBL, cw, step - LBL - 3);    cy += step + 2;
    child(children() - 1)->resize(gx, cy, cw, save_h);     // Save button (last child)
}

void PreferencesPanel::apply_all() {
    for (const Row& r : rows_) *r.target = r.slider->value();
    if (on_change_) on_change_();
}

void PreferencesPanel::slider_cb(Fl_Widget* w, void* data) {
    auto* d = static_cast<PreferencesPanel*>(data);
    for (const Row& r : d->rows_)
        if (r.slider == w) { r.input->value(r.slider->value()); break; }
    d->apply_all();
}

void PreferencesPanel::input_cb(Fl_Widget* w, void* data) {
    auto* d = static_cast<PreferencesPanel*>(data);
    for (const Row& r : d->rows_)
        if (r.input == w) { r.slider->value(r.input->value()); break; }
    d->apply_all();
}

void PreferencesPanel::theme_cb(Fl_Widget* w, void* data) {
    auto* d = static_cast<PreferencesPanel*>(data);
    const char* name = static_cast<Fl_Choice*>(w)->text();
    if (name && d->on_set_theme_) d->on_set_theme_(name);
}

void PreferencesPanel::bond_color_cb(Fl_Widget* w, void* data) {
    auto* d = static_cast<PreferencesPanel*>(data);
    int i = static_cast<Fl_Choice*>(w)->value();
    if (i >= 0 && i < static_cast<int>(sizeof(kBondPresets) / sizeof(kBondPresets[0])))
        settings().bond_color = kBondPresets[i].rgb;
    if (d->on_change_) d->on_change_();
}

void PreferencesPanel::shading_cb(Fl_Widget* w, void* data) {
    auto* d = static_cast<PreferencesPanel*>(data);
    settings().atom_shading = static_cast<Fl_Choice*>(w)->value();  // 0 flat / 1 simple / 2 full
    if (d->on_change_) d->on_change_();
}

void PreferencesPanel::save_cb(Fl_Widget*, void*) { save_settings(); }

void PreferencesPanel::retheme() {
    color(theme::fl_rgb(theme::BG_PANEL));
    for (const Row& r : rows_) {
        r.slider->color(theme::fl_rgb(theme::BG_VIEWPORT));
        r.slider->selection_color(theme::fl_rgb(theme::TEXT_DIM));
        r.slider->labelcolor(theme::fl_rgb(theme::TEXT_DIM));
        r.input->color(theme::fl_rgb(theme::BG_VIEWPORT));
        r.input->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    }
    for (Fl_Choice* c : {theme_, bond_color_, shading_}) {
        c->color(theme::fl_rgb(theme::BG_VIEWPORT));
        c->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
        c->labelcolor(theme::fl_rgb(theme::TEXT_DIM));
    }
    redraw();
}

}  // namespace xyzedit
