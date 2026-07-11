#include "gui/preferences.h"

#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>

#include <algorithm>
#include <cmath>

#include "core/app_host.h"
#include "core/settings.h"
#include "gui/clean_choice.h"
#include "gui/clean_slider.h"
#include "gui/clean_value_input.h"
#include "gui/theme.h"
#include "gui/x11_fast.h"

namespace xyzedit {

namespace {
constexpr int PAD = 8;
constexpr int LBL = 15;
constexpr int ROWH = 20;
constexpr int GAP = 8;
constexpr int IN_W = 46;    // value box width
constexpr int MAX_W = 240;  // cap the control width; extra space becomes margin

double round_dp(double v, int dp) {
    double f = std::pow(10.0, dp);
    return std::round(v * f) / f;
}

struct BondPreset { const char* label; uint32_t rgb; };
constexpr BondPreset kBondPresets[] = {
    {"light grey", 0xC0C0C0}, {"grey", 0x808080}, {"dark grey", 0x606060},
    {"white", 0xFFFFFF}, {"black", 0x303030}, {"steel", 0x4A6A8A},
};
constexpr BondPreset kOutlinePresets[] = {
    {"black", 0x000000}, {"dark grey", 0x303030}, {"grey", 0x808080},
    {"white", 0xFFFFFF}, {"steel", 0x4A6A8A},
};
// base16 accent slots the selection highlight can use (each theme styles its own).
struct AccentSlot { const char* label; int slot; };
constexpr AccentSlot kAccentSlots[] = {
    {"red", 8}, {"orange", 9}, {"yellow", 10}, {"green", 11},
    {"cyan", 12}, {"blue", 13}, {"magenta", 14},
};
}  // namespace

void PreferencesPanel::add_row(const char* label, double lo, double hi, double* target, double def) {
    auto* s = new CleanSlider(0, 0, 10, ROWH);
    s->copy_label(label);
    s->default_value = def;
    s->align(FL_ALIGN_TOP_LEFT);
    s->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    s->labelsize(11);
    s->bounds(lo, hi);
    s->value(*target);
    s->callback(slider_cb, this);

    auto* in = new CleanValueInput(0, 0, 10, ROWH);
    in->box(FL_RFLAT_BOX);
    in->color(theme::fl_rgb(theme::BG_VIEWPORT));
    in->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    in->textsize(11);
    in->bounds(lo, hi);
    in->step(0.001);  // typed values snap to 3 dp (display stays 2 dp)
    in->value(*target);
    in->callback(input_cb, this);
    // Commit (round + reformat) only on Enter or focus-out, not on every keystroke,
    // so typing "0.125" isn't rounded/reformatted mid-entry.
    in->when(FL_WHEN_ENTER_KEY | FL_WHEN_RELEASE);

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
    add_row("Outline width", 0.0, 5.0, &s.outline_width,     d.outline_width);
    add_row("Fog",           0.0, 2.0, &s.fog_strength,      d.fog_strength);
    add_row("Gradient",      0.0, 0.5, &s.gradient_strength, d.gradient_strength);
    add_row("Atom theming",  0.0, 1.0, &s.atom_theme,        d.atom_theme);

    auto mk_choice = [&](const char* label) {
        auto* c = new CleanChoice(0, 0, 10, ROWH, label);
        c->align(FL_ALIGN_TOP_LEFT);
        c->box(FL_RFLAT_BOX);
        c->color(theme::fl_rgb(theme::BG_VIEWPORT));
        c->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
        c->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
        c->labelsize(11);
        return c;
    };
    theme_ = mk_choice("Theme");
    {
        int tsel = 0, ti = 0;
        for (const auto& name : colors::list_themes()) {
            theme_->add(name.c_str());
            if (name == s.theme) tsel = ti;
            ++ti;
        }
        theme_->value(tsel);
    }
    theme_->callback(theme_cb, this);

    bond_color_ = mk_choice("Bond colour");
    int bsel = 0;
    for (int i = 0; i < static_cast<int>(sizeof(kBondPresets) / sizeof(kBondPresets[0])); ++i) {
        bond_color_->add(kBondPresets[i].label);
        if (kBondPresets[i].rgb == s.bond_color) bsel = i;
    }
    bond_color_->value(bsel);
    bond_color_->callback(bond_color_cb, this);

    outline_color_ = mk_choice("Outline colour");
    int osel = 0;
    for (int i = 0; i < static_cast<int>(sizeof(kOutlinePresets) / sizeof(kOutlinePresets[0])); ++i) {
        outline_color_->add(kOutlinePresets[i].label);
        if (kOutlinePresets[i].rgb == s.outline_color) osel = i;
    }
    outline_color_->value(osel);
    outline_color_->callback(outline_color_cb, this);

    highlight_ = mk_choice("Highlight");
    int hsel = 2;  // yellow (slot 10) default
    for (int i = 0; i < static_cast<int>(sizeof(kAccentSlots) / sizeof(kAccentSlots[0])); ++i) {
        highlight_->add(kAccentSlots[i].label);
        if (kAccentSlots[i].slot == s.highlight_slot) hsel = i;
    }
    highlight_->value(hsel);
    highlight_->callback(highlight_cb, this);

    // Cel-shade detail (fewer bands = cheaper over SSH). The Gradient slider sets
    // the shading intensity. Options are ordered to match atom_shading (0/1/2).
    shading_ = mk_choice("Shading");
    shading_->add("flat");              // 0
    shading_->add("simple");            // 1
    shading_->add("simple, fast drag"); // 2 — simple, drops a band while dragging
    shading_->add("full, fast drag");   // 3 — full, drops a band while dragging
    shading_->add("full");              // 4 — always full detail
    shading_->value(std::clamp(s.atom_shading, 0, 4));
    shading_->callback(shading_cb, this);

#ifdef XYZEDIT_X11_FAST
    // Raw-X11 viewport for SSH X-forwarding. Only exists in builds that compile
    // the fast path (Linux/X11 cairo) so it can't be ticked where it can't work.
    remote_ = new Fl_Check_Button(0, 0, 10, ROWH, "Remote draw (SSH)");
    remote_->labelsize(11);
    remote_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    remote_->selection_color(theme::fl_rgb(theme::TEXT_PRIMARY));
    remote_->value(s.remote_render ? 1 : 0);
    remote_->callback(remote_cb, this);
#endif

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
    int items = static_cast<int>(rows_.size()) + 5;  // sliders + choices (checkbox shares the Save row)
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
    theme_->resize(gx, cy + LBL, cw, step - LBL - 3);         cy += step;
    bond_color_->resize(gx, cy + LBL, cw, step - LBL - 3);    cy += step;
    outline_color_->resize(gx, cy + LBL, cw, step - LBL - 3); cy += step;
    highlight_->resize(gx, cy + LBL, cw, step - LBL - 3);     cy += step;
    shading_->resize(gx, cy + LBL, cw, step - LBL - 3);       cy += step + 2;
    // Last row: remote-draw checkbox (when built in) beside the Save button.
    int save_w = remote_ ? cw / 2 - 3 : cw;
    if (remote_) remote_->resize(gx, cy, cw - save_w - 6, save_h);
    child(children() - 1)->resize(gx + cw - save_w, cy, save_w, save_h);  // Save button (last child)
}

void PreferencesPanel::apply_all() {
    if (on_change_) on_change_();
}

void PreferencesPanel::slider_cb(Fl_Widget* w, void* data) {
    auto* d = static_cast<PreferencesPanel*>(data);
    for (const Row& r : d->rows_)
        if (r.slider == w) {
            double v = round_dp(r.slider->value(), 2);  // sliders snap to 2 dp
            *r.target = v; r.slider->value(v);
            r.input->value(v); static_cast<CleanValueInput*>(r.input)->refresh(); break;
        }
    d->apply_all();
}

void PreferencesPanel::input_cb(Fl_Widget* w, void* data) {
    auto* d = static_cast<PreferencesPanel*>(data);
    for (const Row& r : d->rows_)
        if (r.input == w) {
            double v = round_dp(r.input->value(), 3);   // typed values snap to 3 dp
            *r.target = v; r.slider->value(v);
            r.input->value(v); static_cast<CleanValueInput*>(r.input)->refresh(); break;
        }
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

void PreferencesPanel::outline_color_cb(Fl_Widget* w, void* data) {
    auto* d = static_cast<PreferencesPanel*>(data);
    int i = static_cast<Fl_Choice*>(w)->value();
    if (i >= 0 && i < static_cast<int>(sizeof(kOutlinePresets) / sizeof(kOutlinePresets[0])))
        settings().outline_color = kOutlinePresets[i].rgb;
    if (d->on_change_) d->on_change_();
}

void PreferencesPanel::highlight_cb(Fl_Widget* w, void* data) {
    auto* d = static_cast<PreferencesPanel*>(data);
    int i = static_cast<Fl_Choice*>(w)->value();
    if (i >= 0 && i < static_cast<int>(sizeof(kAccentSlots) / sizeof(kAccentSlots[0])))
        settings().highlight_slot = kAccentSlots[i].slot;
    // Re-apply the theme so SELECTION_COLOR picks up the new accent slot.
    if (d->on_set_theme_) d->on_set_theme_(settings().theme);
}

void PreferencesPanel::shading_cb(Fl_Widget* w, void* data) {
    auto* d = static_cast<PreferencesPanel*>(data);
    settings().atom_shading = static_cast<Fl_Choice*>(w)->value();  // 0 flat / 1 simple / 2 full
    if (d->on_change_) d->on_change_();
}

void PreferencesPanel::remote_cb(Fl_Widget* w, void* data) {
    auto* d = static_cast<PreferencesPanel*>(data);
    settings().remote_render = static_cast<Fl_Check_Button*>(w)->value() != 0;
    if (d->on_change_) d->on_change_();
}

void PreferencesPanel::save_cb(Fl_Widget*, void*) { save_settings(); }

void PreferencesPanel::retheme() {
    color(theme::fl_rgb(theme::BG_PANEL));
    for (const Row& r : rows_) {
        r.slider->color(theme::fl_rgb(theme::BG_VIEWPORT));
        r.slider->selection_color(theme::fl_rgb(theme::TEXT_DIM));
        r.slider->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
        r.input->color(theme::fl_rgb(theme::BG_VIEWPORT));
        r.input->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    }
    for (Fl_Choice* c : {theme_, bond_color_, outline_color_, highlight_, shading_}) {
        c->color(theme::fl_rgb(theme::BG_VIEWPORT));
        c->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
        c->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    }
    if (remote_) {
        remote_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
        remote_->selection_color(theme::fl_rgb(theme::TEXT_PRIMARY));
    }
    redraw();
}

}  // namespace xyzedit
