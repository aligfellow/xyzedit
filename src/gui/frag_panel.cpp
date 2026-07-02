#include "gui/frag_panel.h"

#include <FL/Fl.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <cstdio>

#include "core/app_host.h"
#include "core/fragments.h"
#include "gui/theme.h"

namespace xyzedit {

namespace {
constexpr int ROW = 24;   // input row height
constexpr int PAD = 4;
}  // namespace

FragPanel::FragPanel(int x, int y, int w, int h, const std::string& fragments_dir)
    : Fl_Group(x, y, w, h), fragments_dir_(fragments_dir) {
    box(FL_FLAT_BOX);
    color(theme::fl_rgb(theme::BG_PANEL));

    auto style_input = [](Fl_Widget* in) {
        in->box(FL_FLAT_BOX);
        in->color(theme::fl_rgb(theme::BG_VIEWPORT));
        in->labelcolor(theme::fl_rgb(theme::TEXT_DIM));
    };

    smiles_ = new Fl_Input(0, 0, 10, 10, "");
    style_input(smiles_);
    smiles_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    smiles_->textsize(12);
    smiles_->tooltip("SMILES -> load fragment (:smi). Press Enter.");
    smiles_->when(FL_WHEN_ENTER_KEY);
    smiles_->callback(smiles_cb, this);

    choice_ = new Fl_Choice(0, 0, 10, 10, "");
    choice_->box(FL_FLAT_BOX);
    choice_->color(theme::fl_rgb(theme::BG_VIEWPORT));
    choice_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    choice_->textsize(12);
    choice_->tooltip("Pick a predefined fragment (:f name)");
    choice_->callback(choice_cb, this);

    elem_ = new Fl_Input(0, 0, 10, 10, "");
    style_input(elem_);
    elem_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    elem_->textsize(12);
    elem_->tooltip("Element symbol for Add/Swap");

    add_ = new Fl_Button(0, 0, 10, 10, "Add");
    add_->box(FL_RFLAT_BOX);
    add_->color(theme::fl_rgb(theme::BG_TOOLBAR));
    add_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    add_->labelsize(11);
    add_->tooltip("Add saturated atom fragment (:atom)");
    add_->callback(add_cb, this);

    swap_ = new Fl_Button(0, 0, 10, 10, "Swap");
    swap_->box(FL_RFLAT_BOX);
    swap_->color(theme::fl_rgb(theme::BG_TOOLBAR));
    swap_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    swap_->labelsize(11);
    swap_->tooltip("Swap selected atom's element in place (:swap)");
    swap_->callback(swap_cb, this);

    frag_view_ = new MolViewport(0, 0, 10, 10);
    frag_view_->view.show_numbers = true;
    frag_view_->highlight_expendable = true;
    frag_view_->show_empty_text = false;
    frag_view_->callback(frag_view_cb, this);

    end();
    populate_choice();
    layout_children();
}

void FragPanel::populate_choice() {
    choice_->clear();
    choice_->add("fragment...");  // placeholder at index 0
    auto names = list_fragments(fragments_dir_);
    std::sort(names.begin(), names.end());
    for (const auto& n : names) choice_->add(n.c_str());
    choice_->value(0);
}

void FragPanel::resize(int x, int y, int w, int h) {
    Fl_Group::resize(x, y, w, h);
    layout_children();
}

void FragPanel::layout_children() {
    int gx = x(), gy = y(), gw = w();
    int r1 = gy + PAD;
    int r2 = r1 + ROW + 2;
    int vy = r2 + ROW + 2;

    smiles_->resize(gx + PAD, r1, gw - 2 * PAD, ROW);

    int bw = 26;                        // add / swap buttons
    int ew = 44;                        // element input
    int cw = gw - 2 * PAD - ew - 2 * bw - 3 * 2;  // dropdown fills the rest
    if (cw < 40) cw = 40;
    int cx = gx + PAD;
    choice_->resize(cx, r2, cw, ROW);            cx += cw + 2;
    elem_->resize(cx, r2, ew, ROW);              cx += ew + 2;
    add_->resize(cx, r2, bw, ROW);               cx += bw + 2;
    swap_->resize(cx, r2, bw, ROW);

    frag_view_->resize(gx, vy, gw, gy + h() - vy);
}

void FragPanel::load_fragment_view() {
    if (!host_) return;
    frag_view_->set_molecule(host_->fragment.empty() ? nullptr : &host_->fragment);
    refresh_view();
}

void FragPanel::refresh_view() {
    if (!host_) return;
    frag_view_->selection.clear();
    if (!host_->fragment.empty()) {
        if (host_->hot_atom && *host_->hot_atom < host_->fragment.size())
            frag_view_->selection.push_back(*host_->hot_atom);
        if (host_->expendable_h && *host_->expendable_h < host_->fragment.size())
            frag_view_->selection.push_back(*host_->expendable_h);
    }
    frag_view_->redraw();
    Fl_Group::redraw();
}

void FragPanel::draw() {
    Fl_Group::draw();
    if (!host_) return;

    const int vx = frag_view_->x(), vy = frag_view_->y();
    const int vw = frag_view_->w(), vh = frag_view_->h();

    // :f with no fragment loaded -> full fragment name list over the viewer area.
    if (host_->fragment.empty() && host_->show_frag_list) {
        auto names = list_fragments(fragments_dir_);
        std::sort(names.begin(), names.end());
        int fsz = std::clamp(vw / 16, 10, 15);
        int flh = fsz + 4;
        int rows = std::max((vh - 8) / flh, 1);
        int cols = std::max((static_cast<int>(names.size()) + rows - 1) / rows, 1);
        int col_w = (vw - 12) / cols;
        fl_font(FL_COURIER, fsz);
        fl_color(theme::fl_rgb(theme::TEXT_DIM));
        for (int i = 0; i < static_cast<int>(names.size()); ++i) {
            int c = i / rows, rr = i % rows;
            int fx = vx + 8 + c * col_w, fy = vy + fsz + 4 + rr * flh;
            if (fx >= vx + vw) break;
            fl_draw(names[i].c_str(), fx, fy);
        }
        return;
    }
    if (host_->fragment.empty()) {
        fl_font(FL_COURIER, 12);
        fl_color(theme::fl_rgb(theme::TEXT_DIM));
        fl_draw("pick / type SMILES / :f", vx + 8, vy + vh / 2);
        return;
    }

    // Merge banner + hot/expendable status overlay.
    if (host_->merge_pending) {
        fl_push_clip(vx, vy, vw, 18);
        fl_font(FL_COURIER_BOLD, 11);
        fl_color(theme::fl_rgb(theme::SELECTION_COLOR));
        fl_draw("MERGE - click main mol (Esc)", vx + 6, vy + 12);
        fl_pop_clip();
    }
    if (host_->hot_atom && *host_->hot_atom < host_->fragment.size()) {
        char buf[64];
        if (host_->expendable_h && *host_->expendable_h < host_->fragment.size())
            snprintf(buf, sizeof(buf), "%s%d hot  %s%d removed",
                     host_->fragment.atoms[*host_->hot_atom].symbol.c_str(), *host_->hot_atom,
                     host_->fragment.atoms[*host_->expendable_h].symbol.c_str(), *host_->expendable_h);
        else
            snprintf(buf, sizeof(buf), "%s%d hot",
                     host_->fragment.atoms[*host_->hot_atom].symbol.c_str(), *host_->hot_atom);
        fl_font(FL_COURIER, 11);
        fl_color(theme::fl_rgb(theme::TEXT_DIM));
        fl_draw(buf, vx + 6, vy + vh - 6);
    }
}

void FragPanel::retheme() {
    color(theme::fl_rgb(theme::BG_PANEL));
    for (Fl_Widget* in : {static_cast<Fl_Widget*>(smiles_), static_cast<Fl_Widget*>(elem_)}) {
        in->color(theme::fl_rgb(theme::BG_VIEWPORT));
    }
    smiles_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    elem_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    choice_->color(theme::fl_rgb(theme::BG_VIEWPORT));
    choice_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    add_->color(theme::fl_rgb(theme::BG_TOOLBAR));
    add_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    swap_->color(theme::fl_rgb(theme::BG_TOOLBAR));
    swap_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    redraw();
}

void FragPanel::smiles_cb(Fl_Widget* w, void* data) {
    auto* p = static_cast<FragPanel*>(data);
    if (!p->host_) return;
    std::string smi = static_cast<Fl_Input*>(w)->value();
    if (!smi.empty()) p->host_->execute_command(":smi " + smi);
}

void FragPanel::choice_cb(Fl_Widget* w, void* data) {
    auto* p = static_cast<FragPanel*>(data);
    auto* c = static_cast<Fl_Choice*>(w);
    if (!p->host_ || c->value() <= 0) return;  // 0 is the placeholder
    if (const char* name = c->text()) p->host_->execute_command(std::string(":f ") + name);
}

void FragPanel::add_cb(Fl_Widget*, void* data) {
    auto* p = static_cast<FragPanel*>(data);
    if (!p->host_) return;
    std::string el = p->elem_->value();
    if (el.empty()) { p->host_->set_warning("Type an element symbol first"); return; }
    p->host_->execute_command(":atom " + el);
}

void FragPanel::swap_cb(Fl_Widget*, void* data) {
    auto* p = static_cast<FragPanel*>(data);
    if (!p->host_) return;
    std::string el = p->elem_->value();
    if (el.empty()) { p->host_->set_warning("Type an element symbol first"); return; }
    p->host_->execute_command(":swap " + el);  // swaps selected atoms in place
}

void FragPanel::frag_view_cb(Fl_Widget*, void* data) {
    auto* p = static_cast<FragPanel*>(data);
    if (!p->host_) return;
    auto& sel = p->frag_view_->selection;
    if (sel.empty() || p->host_->fragment.empty()) return;

    p->host_->pick_frag_hot_atom(sel[0]);
    p->refresh_view();
    p->host_->merge_pending = true;
    p->host_->clear_selection();

    auto& frag = p->host_->fragment;
    char buf[96];
    if (p->host_->hot_atom && p->host_->expendable_h)
        snprintf(buf, sizeof(buf), "%s%d hot, removes %s%d - click atom in main mol to merge",
                 frag.atoms[*p->host_->hot_atom].symbol.c_str(), *p->host_->hot_atom,
                 frag.atoms[*p->host_->expendable_h].symbol.c_str(), *p->host_->expendable_h);
    else if (p->host_->hot_atom)
        snprintf(buf, sizeof(buf), "%s%d hot - click atom in main mol to merge",
                 frag.atoms[*p->host_->hot_atom].symbol.c_str(), *p->host_->hot_atom);
    else
        snprintf(buf, sizeof(buf), "Click atom in main mol to merge");
    p->host_->set_status(buf);
}

}  // namespace xyzedit
