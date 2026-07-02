#include "gui/preferences.h"

#include <FL/Fl_Button.H>

#include "core/app_host.h"
#include "core/settings.h"
#include "gui/clean_choice.h"
#include "gui/clean_slider.h"
#include "gui/theme.h"

namespace xyzedit {

namespace {
struct BondPreset { const char* label; uint32_t rgb; };
constexpr BondPreset kBondPresets[] = {
    {"light grey", 0xC0C0C0}, {"grey", 0x808080}, {"dark grey", 0x606060},
    {"white", 0xFFFFFF}, {"black", 0x303030}, {"steel", 0x4A6A8A},
};
constexpr int LABEL_COL_W = 76;
constexpr int INPUT_COL_W = 48;
}  // namespace

void PreferencesPanel::add_row(int row, const char* label, double lo, double hi,
                               double* target, double def) {
    auto* lb = new Fl_Box(0, 0, 0, 0);
    lb->copy_label(label);
    lb->box(FL_NO_BOX);
    lb->labelcolor(theme::fl_rgb(theme::TEXT_DIM));
    lb->labelsize(11);
    lb->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    widget(lb, row, 0);
    labels_.push_back(lb);

    auto* s = new CleanSlider(0, 0, 0, 0);
    s->default_value = def;
    s->bounds(lo, hi);
    s->value(*target);
    s->callback(slider_cb, this);
    widget(s, row, 1);

    auto* in = new Fl_Value_Input(0, 0, 0, 0);
    in->box(FL_RFLAT_BOX);
    in->color(theme::fl_rgb(theme::BG_VIEWPORT));
    in->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    in->textsize(11);
    in->bounds(lo, hi);
    in->value(*target);
    in->callback(input_cb, this);
    widget(in, row, 2);

    rows_.push_back({s, in, target});
}

PreferencesPanel::PreferencesPanel(int x, int y, int w, int h, AppHost* host,
                                   std::function<void()> on_change,
                                   std::function<void(const std::string&)> on_set_theme)
    : Fl_Grid(x, y, w, h), host_(host),
      on_change_(std::move(on_change)), on_set_theme_(std::move(on_set_theme)) {
    box(FL_FLAT_BOX);
    color(theme::fl_rgb(theme::BG_PANEL));

    layout(9, 3, 8, 8);           // 9 rows, 3 cols, margin 8, gap 8
    col_width(0, LABEL_COL_W);
    col_weight(0, 0);
    col_weight(1, 100);           // slider column stretches
    col_width(2, INPUT_COL_W);
    col_weight(2, 0);

    RenderSettings& s = settings();
    RenderSettings d;
    add_row(0, "Atom size",     0.3, 3.0, &s.atom_scale,        d.atom_scale);
    add_row(1, "Bond width",    1.0, 6.0, &s.bond_width,        d.bond_width);
    add_row(2, "Outline width", 0.0, 4.0, &s.outline_width,     d.outline_width);
    add_row(3, "Fog",           0.0, 2.0, &s.fog_strength,      d.fog_strength);
    add_row(4, "Gradient",      0.0, 1.5, &s.gradient_strength, d.gradient_strength);

    auto add_label = [&](const char* text, int row) {
        auto* lb = new Fl_Box(0, 0, 0, 0);
        lb->copy_label(text);
        lb->box(FL_NO_BOX);
        lb->labelcolor(theme::fl_rgb(theme::TEXT_DIM));
        lb->labelsize(11);
        lb->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
        widget(lb, row, 0);
        labels_.push_back(lb);
    };
    auto mk_choice = [&](int row) {
        auto* c = new CleanChoice(0, 0, 0, 0);
        c->box(FL_RFLAT_BOX);
        c->color(theme::fl_rgb(theme::BG_VIEWPORT));
        c->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
        widget(c, row, 1, 1, 2);  // span slider + value columns
        return c;
    };
    add_label("Theme", 5);
    theme_ = mk_choice(5);
    theme_->add("dark");
    theme_->add("light");
    theme_->value(s.theme == "light" ? 1 : 0);
    theme_->callback(theme_cb, this);

    add_label("Bonds", 6);
    bond_color_ = mk_choice(6);
    int bsel = 0;
    for (int i = 0; i < static_cast<int>(sizeof(kBondPresets) / sizeof(kBondPresets[0])); ++i) {
        bond_color_->add(kBondPresets[i].label);
        if (kBondPresets[i].rgb == s.bond_color) bsel = i;
    }
    bond_color_->value(bsel);
    bond_color_->callback(bond_color_cb, this);

    auto* save = new Fl_Button(0, 0, 0, 0, "Save to config");
    save->box(FL_RFLAT_BOX);
    save->color(theme::fl_rgb(theme::BG_TOOLBAR));
    save->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    save->labelsize(11);
    save->callback(save_cb, this);
    widget(save, 8, 0, 1, 3);  // span all columns

    end();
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

void PreferencesPanel::save_cb(Fl_Widget*, void*) { save_settings(); }

void PreferencesPanel::retheme() {
    color(theme::fl_rgb(theme::BG_PANEL));
    for (Fl_Box* lb : labels_) lb->labelcolor(theme::fl_rgb(theme::TEXT_DIM));
    for (const Row& r : rows_) {
        r.input->color(theme::fl_rgb(theme::BG_VIEWPORT));
        r.input->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    }
    for (Fl_Choice* c : {theme_, bond_color_}) {
        c->color(theme::fl_rgb(theme::BG_VIEWPORT));
        c->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    }
    redraw();
}

}  // namespace xyzedit
