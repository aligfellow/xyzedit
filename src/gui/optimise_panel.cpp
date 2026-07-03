#include "gui/optimise_panel.h"

#include <string>

#include "core/app_host.h"
#include "core/settings.h"
#include "gui/clean_choice.h"
#include "gui/theme.h"

namespace xyzedit {

namespace {
constexpr int PAD = 8;
constexpr int LBL = 15;
constexpr int ROW = 22;
constexpr int GAP = 8;
}  // namespace

OptimisePanel::OptimisePanel(int x, int y, int w, int h, AppHost* host)
    : Fl_Group(x, y, w, h), host_(host) {
    box(FL_FLAT_BOX);
    color(theme::fl_rgb(theme::BG_PANEL));

    auto mk_choice = [&](const char* label) {
        auto* c = new CleanChoice(0, 0, 10, ROW, label);
        c->align(FL_ALIGN_TOP_LEFT);
        c->box(FL_RFLAT_BOX);
        c->color(theme::fl_rgb(theme::BG_VIEWPORT));
        c->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
        c->labelcolor(theme::fl_rgb(theme::TEXT_SECONDARY));
        c->labelsize(11);
        return c;
    };
    method_ = mk_choice("Method");
    method_->add("gfnff");
    method_->add("gfn2");
    method_->add("gxtb");
    method_->value(0);

    level_ = mk_choice("Level");
    level_->add("sloppy");
    level_->add("loose");
    level_->add("normal");
    level_->add("tight");
    level_->value(1);

    cores_ = new Fl_Spinner(0, 0, 10, ROW, "Cores");
    cores_->align(FL_ALIGN_TOP_LEFT);
    cores_->type(FL_INT_INPUT);
    cores_->minimum(1);
    cores_->maximum(1024);
    cores_->step(1);
    cores_->value(settings().opt_threads);  // persisted default (config)
    cores_->box(FL_RFLAT_BOX);
    cores_->color(theme::fl_rgb(theme::BG_VIEWPORT));
    cores_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    cores_->labelcolor(theme::fl_rgb(theme::TEXT_SECONDARY));
    cores_->labelsize(11);
    cores_->callback(cores_cb, this);

    run_ = new Fl_Button(0, 0, 10, ROW + 2, "Optimise");
    run_->box(FL_RFLAT_BOX);
    run_->color(theme::fl_rgb(theme::BG_TOOLBAR));
    run_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    run_->labelsize(12);
    run_->callback(run_cb, this);

    hint_ = new Fl_Box(0, 0, 10, 10,
                       "Select atoms (shift-drag a box) to optimise only those; "
                       "with nothing selected, all atoms are optimised.");
    hint_->box(FL_FLAT_BOX);
    hint_->color(theme::fl_rgb(theme::BG_PANEL));
    hint_->labelcolor(theme::fl_rgb(theme::TEXT_SECONDARY));
    hint_->labelsize(11);
    hint_->align(FL_ALIGN_TOP_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_WRAP);

    end();
    layout_children();
}

void OptimisePanel::resize(int x, int y, int w, int h) {
    Fl_Group::resize(x, y, w, h);
    layout_children();
}

void OptimisePanel::layout_children() {
    int gx = x() + PAD, gw = w() - 2 * PAD;
    int cy = y() + PAD;
    method_->resize(gx, cy + LBL, gw, ROW); cy += LBL + ROW + GAP;
    level_->resize(gx, cy + LBL, gw, ROW);  cy += LBL + ROW + GAP;
    cores_->resize(gx, cy + LBL, gw, ROW);  cy += LBL + ROW + GAP;
    run_->resize(gx, cy, gw, ROW + 2);      cy += ROW + 2 + GAP + 4;
    hint_->resize(gx, cy, gw, 60);
}

void OptimisePanel::run_cb(Fl_Widget*, void* data) {
    auto* p = static_cast<OptimisePanel*>(data);
    int cores = static_cast<int>(p->cores_->value());
    std::string cmd = ":o";
    if (p->host_->get_selection().empty()) cmd += " all";
    cmd += std::string(" ") + p->method_->text() + " l=" + p->level_->text() +
           " n=" + std::to_string(cores);
    p->host_->execute_command(cmd);
}

// Persist the chosen core count to the config so it reloads next run.
void OptimisePanel::cores_cb(Fl_Widget*, void* data) {
    auto* p = static_cast<OptimisePanel*>(data);
    settings().opt_threads = static_cast<int>(p->cores_->value());
    save_settings();
}

void OptimisePanel::retheme() {
    color(theme::fl_rgb(theme::BG_PANEL));
    for (Fl_Choice* c : {method_, level_}) {
        c->color(theme::fl_rgb(theme::BG_VIEWPORT));
        c->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
        c->labelcolor(theme::fl_rgb(theme::TEXT_SECONDARY));
    }
    cores_->color(theme::fl_rgb(theme::BG_VIEWPORT));
    cores_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    cores_->labelcolor(theme::fl_rgb(theme::TEXT_SECONDARY));
    run_->color(theme::fl_rgb(theme::BG_TOOLBAR));
    run_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    hint_->color(theme::fl_rgb(theme::BG_PANEL));
    hint_->labelcolor(theme::fl_rgb(theme::TEXT_SECONDARY));
    redraw();
}

}  // namespace xyzedit
