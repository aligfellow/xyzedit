#include "gui/preferences.h"

#include <FL/Fl_Button.H>

#include "core/settings.h"
#include "gui/theme.h"

namespace xyzedit {

namespace {
constexpr int PAD = 8;
constexpr int LBL = 15;   // label height above each slider
constexpr int SLH = 20;   // slider height
constexpr int ROWH = LBL + SLH + 8;

// Predefined bond colours (label -> 0xRRGGBB; 0 = default grey).
struct BondPreset { const char* label; uint32_t rgb; };
constexpr BondPreset kBondPresets[] = {
    {"auto (grey)", 0}, {"white", 0xFFFFFF}, {"silver", 0xC0C0C0},
    {"grey", 0x808080}, {"dark", 0x404040}, {"steel", 0x4A6A8A},
};
}  // namespace

Fl_Value_Slider* PreferencesPanel::add_slider(const char* label, double lo, double hi, double val) {
    auto* s = new Fl_Value_Slider(0, 0, 10, SLH, label);
    s->type(FL_HOR_NICE_SLIDER);
    s->align(FL_ALIGN_TOP_LEFT);   // label sits above -> fits a narrow sidebar
    s->box(FL_FLAT_BOX);
    s->color(theme::fl_rgb(theme::BG_VIEWPORT));
    s->selection_color(theme::fl_rgb(theme::SELECTION_COLOR));
    s->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    s->labelcolor(theme::fl_rgb(theme::TEXT_DIM));
    s->labelsize(11);
    s->textsize(11);
    s->bounds(lo, hi);
    s->value(val);
    s->callback(changed_cb, this);
    return s;
}

PreferencesPanel::PreferencesPanel(int x, int y, int w, int h,
                                   std::function<void()> on_change,
                                   std::function<void(const std::string&)> on_set_theme)
    : Fl_Group(x, y, w, h),
      on_change_(std::move(on_change)), on_set_theme_(std::move(on_set_theme)) {
    box(FL_FLAT_BOX);
    color(theme::fl_rgb(theme::BG_PANEL));

    const RenderSettings& s = settings();
    atom_    = add_slider("Atom size",     0.3, 3.0, s.atom_scale);
    bond_    = add_slider("Bond width",    1.0, 6.0, s.bond_width);
    outline_ = add_slider("Outline width", 0.0, 4.0, s.outline_width);
    fog_     = add_slider("Fog",           0.0, 2.0, s.fog_strength);
    grad_    = add_slider("Gradient",      0.0, 1.5, s.gradient_strength);

    theme_ = new Fl_Choice(0, 0, 10, SLH, "Theme");
    theme_->align(FL_ALIGN_TOP_LEFT);
    theme_->box(FL_FLAT_BOX);
    theme_->color(theme::fl_rgb(theme::BG_VIEWPORT));
    theme_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    theme_->labelcolor(theme::fl_rgb(theme::TEXT_DIM));
    theme_->labelsize(11);
    theme_->add("dark");
    theme_->add("light");
    theme_->value(s.theme == "light" ? 1 : 0);
    theme_->callback(theme_cb, this);

    bond_color_ = new Fl_Choice(0, 0, 10, SLH, "Bond colour");
    bond_color_->align(FL_ALIGN_TOP_LEFT);
    bond_color_->box(FL_FLAT_BOX);
    bond_color_->color(theme::fl_rgb(theme::BG_VIEWPORT));
    bond_color_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    bond_color_->labelcolor(theme::fl_rgb(theme::TEXT_DIM));
    bond_color_->labelsize(11);
    int sel = 0;
    for (int i = 0; i < static_cast<int>(sizeof(kBondPresets) / sizeof(kBondPresets[0])); ++i) {
        bond_color_->add(kBondPresets[i].label);
        if (kBondPresets[i].rgb == s.bond_color) sel = i;
    }
    bond_color_->value(sel);
    bond_color_->callback(bond_color_cb, this);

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
    int gx = x() + PAD, gw = w() - 2 * PAD;
    int cy = y() + PAD;
    for (Fl_Value_Slider* s : {atom_, bond_, outline_, fog_, grad_}) {
        s->resize(gx, cy + LBL, gw, SLH);
        cy += ROWH;
    }
    theme_->resize(gx, cy + LBL, gw, SLH);
    cy += ROWH;
    bond_color_->resize(gx, cy + LBL, gw, SLH);
    cy += ROWH + 4;
    // The Save button is the last child.
    child(children() - 1)->resize(gx, cy, gw, 24);
}

void PreferencesPanel::changed_cb(Fl_Widget*, void* data) {
    auto* d = static_cast<PreferencesPanel*>(data);
    RenderSettings& s = settings();
    s.atom_scale        = d->atom_->value();
    s.bond_width        = d->bond_->value();
    s.outline_width     = d->outline_->value();
    s.fog_strength      = d->fog_->value();
    s.gradient_strength = d->grad_->value();
    if (d->on_change_) d->on_change_();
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

void PreferencesPanel::save_cb(Fl_Widget*, void*) {
    save_settings();
}

void PreferencesPanel::retheme() {
    color(theme::fl_rgb(theme::BG_PANEL));
    for (Fl_Value_Slider* s : {atom_, bond_, outline_, fog_, grad_}) {
        s->color(theme::fl_rgb(theme::BG_VIEWPORT));
        s->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
        s->labelcolor(theme::fl_rgb(theme::TEXT_DIM));
    }
    theme_->color(theme::fl_rgb(theme::BG_VIEWPORT));
    theme_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    bond_color_->color(theme::fl_rgb(theme::BG_VIEWPORT));
    bond_color_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    redraw();
}

}  // namespace xyzedit
