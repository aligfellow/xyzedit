#include "gui/preferences.h"

#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>

#include "core/settings.h"
#include "gui/theme.h"

namespace xyzedit {

Fl_Value_Slider* PreferencesDialog::add_slider(int y, const char* label,
                                               double lo, double hi, double val) {
    auto* s = new Fl_Value_Slider(120, y, 170, 22, label);
    s->type(FL_HOR_NICE_SLIDER);
    s->align(FL_ALIGN_LEFT);
    s->box(FL_FLAT_BOX);
    s->color(theme::fl_rgb(theme::BG_VIEWPORT));
    s->selection_color(theme::fl_rgb(theme::SELECTION_COLOR));
    s->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    s->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    s->bounds(lo, hi);
    s->value(val);
    s->callback(changed_cb, this);
    return s;
}

PreferencesDialog::PreferencesDialog(std::function<void()> on_change,
                                     std::function<void(const std::string&)> on_set_theme)
    : Fl_Window(340, 250, "Preferences"),
      on_change_(std::move(on_change)), on_set_theme_(std::move(on_set_theme)) {
    color(theme::fl_rgb(theme::BG_PANEL));

    const RenderSettings& s = settings();
    atom_    = add_slider(16,  "Atom size",   0.3, 3.0, s.atom_scale);
    bond_    = add_slider(46,  "Bond width",  1.0, 6.0, s.bond_width);
    outline_ = add_slider(76,  "Outline",     0.0, 4.0, s.outline_width);
    fog_     = add_slider(106, "Fog",         0.0, 2.0, s.fog_strength);
    grad_    = add_slider(136, "Gradient",    0.0, 1.5, s.gradient_strength);

    theme_ = new Fl_Choice(120, 168, 170, 24, "Theme");
    theme_->align(FL_ALIGN_LEFT);
    theme_->box(FL_FLAT_BOX);
    theme_->color(theme::fl_rgb(theme::BG_VIEWPORT));
    theme_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    theme_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    theme_->add("dark");
    theme_->add("light");
    theme_->value(s.theme == "light" ? 1 : 0);
    theme_->callback(theme_cb, this);

    auto* save = new Fl_Button(120, 208, 80, 26, "Save");
    save->callback(save_cb, this);
    auto* close = new Fl_Button(210, 208, 80, 26, "Close");
    close->callback(close_cb, this);

    end();
    set_non_modal();
}

void PreferencesDialog::changed_cb(Fl_Widget*, void* data) {
    auto* d = static_cast<PreferencesDialog*>(data);
    RenderSettings& s = settings();
    s.atom_scale       = d->atom_->value();
    s.bond_width       = d->bond_->value();
    s.outline_width    = d->outline_->value();
    s.fog_strength     = d->fog_->value();
    s.gradient_strength = d->grad_->value();
    if (d->on_change_) d->on_change_();
}

void PreferencesDialog::theme_cb(Fl_Widget* w, void* data) {
    auto* d = static_cast<PreferencesDialog*>(data);
    const char* name = static_cast<Fl_Choice*>(w)->text();
    if (name && d->on_set_theme_) d->on_set_theme_(name);
}

void PreferencesDialog::save_cb(Fl_Widget*, void* data) {
    (void)data;
    save_settings();
}

void PreferencesDialog::close_cb(Fl_Widget*, void* data) {
    static_cast<PreferencesDialog*>(data)->hide();
}

}  // namespace xyzedit
