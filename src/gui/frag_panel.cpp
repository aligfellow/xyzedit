#include "gui/frag_panel.h"

#include <FL/Fl.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <cstdio>

#include "core/app_host.h"
#include "core/elements.h"
#include "core/fragments.h"
#include "gui/clean_choice.h"
#include "gui/theme.h"

namespace xyzedit {

namespace {
constexpr int ROW = 24;
constexpr int PAD = 4;
constexpr int GAP = 3;
}  // namespace

FragPanel::FragPanel(int x, int y, int w, int h, const std::string& fragments_dir)
    : Fl_Group(x, y, w, h), fragments_dir_(fragments_dir) {
    box(FL_FLAT_BOX);
    color(theme::fl_rgb(theme::BG_PANEL));

    // Viewer first so it sits behind the controls in the child order (drawn on top).
    frag_view_ = new MolViewport(0, 0, 10, 10);
    frag_view_->view.show_numbers = true;
    frag_view_->highlight_expendable = true;
    frag_view_->show_empty_text = false;
    frag_view_->callback(frag_view_cb, this);

    choice_ = new CleanChoice(0, 0, 10, 10, "");
    choice_->box(FL_RFLAT_BOX);
    choice_->color(theme::fl_rgb(theme::BG_VIEWPORT));
    choice_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    choice_->textsize(12);
    choice_->tooltip("Pick a predefined fragment (:f name)");
    choice_->callback(choice_cb, this);

    smiles_ = new Fl_Input(0, 0, 10, 10, "");
    smiles_->box(FL_FLAT_BOX);
    smiles_->color(theme::fl_rgb(theme::BG_VIEWPORT));
    smiles_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    smiles_->textsize(12);
    smiles_->tooltip("SMILES or element -> load fragment (:smi). Press Enter.");
    smiles_->when(FL_WHEN_ENTER_KEY);
    smiles_->callback(smiles_cb, this);

    add_btn_ = new Fl_Button(0, 0, 10, 10, "Add");
    add_btn_->box(FL_RFLAT_BOX);
    add_btn_->labelsize(11);
    add_btn_->tooltip("Add mode: click the main view to place a disconnected fragment");
    add_btn_->callback(add_cb, this);

    merge_btn_ = new Fl_Button(0, 0, 10, 10, "Merge");
    merge_btn_->box(FL_RFLAT_BOX);
    merge_btn_->labelsize(11);
    merge_btn_->tooltip("Merge mode: click a main atom to attach the fragment");
    merge_btn_->callback(merge_cb, this);

    swap_btn_ = new Fl_Button(0, 0, 10, 10, "Swap");
    swap_btn_->box(FL_RFLAT_BOX);
    swap_btn_->labelsize(11);
    swap_btn_->tooltip("Swap mode: click a main atom to change its element to the fragment's");
    swap_btn_->callback(swap_cb, this);

    end();
    populate_choice();
    layout_children();
    update_mode_buttons();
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
    // Controls scale with the panel so they don't look tiny under a huge viewer.
    int row = std::clamp(h() / 16, ROW, 40);
    int fs = std::clamp(row / 2 + 1, 12, 18);
    int ctrl_h = 3 * (row + GAP) + PAD;
    int view_h = std::max(h() - ctrl_h, 40);

    frag_view_->resize(gx, gy, gw, view_h);

    int cy = gy + view_h + PAD;
    choice_->resize(gx + PAD, cy, gw - 2 * PAD, row); choice_->textsize(fs); cy += row + GAP;
    smiles_->resize(gx + PAD, cy, gw - 2 * PAD, row); smiles_->textsize(fs); cy += row + GAP;
    int available = gw - 2 * PAD - 2 * GAP;
    int third = available / 3;
    add_btn_->resize(gx + PAD, cy, third, row);
    merge_btn_->resize(gx + PAD + third + GAP, cy, third, row);
    swap_btn_->resize(gx + PAD + 2 * (third + GAP), cy, available - 2 * third, row);
    add_btn_->labelsize(fs); merge_btn_->labelsize(fs); swap_btn_->labelsize(fs);
}

void FragPanel::update_mode_buttons() {
    bool add = host_ && host_->add_pending;
    bool merge = host_ && host_->merge_pending;
    bool swap = host_ && host_->swap_pending;
    add_btn_->color(theme::fl_rgb(add ? theme::SELECTION_COLOR : theme::BG_TOOLBAR));
    add_btn_->labelcolor(theme::fl_rgb(add ? theme::BG_VIEWPORT : theme::TEXT_PRIMARY));
    merge_btn_->color(theme::fl_rgb(merge ? theme::SELECTION_COLOR : theme::BG_TOOLBAR));
    merge_btn_->labelcolor(theme::fl_rgb(merge ? theme::BG_VIEWPORT : theme::TEXT_PRIMARY));
    swap_btn_->color(theme::fl_rgb(swap ? theme::SELECTION_COLOR : theme::BG_TOOLBAR));
    swap_btn_->labelcolor(theme::fl_rgb(swap ? theme::BG_VIEWPORT : theme::TEXT_PRIMARY));
    add_btn_->redraw();
    merge_btn_->redraw();
    swap_btn_->redraw();
}

void FragPanel::load_fragment_view() {
    if (!host_) return;
    // A freshly loaded fragment enters Merge mode by default.
    if (!host_->fragment.empty()) {
        host_->merge_pending = true;
        host_->add_pending = false;
        host_->swap_pending = false;
    }
    sync_viewer(true);  // new content -> always refit
    update_mode_buttons();
    Fl_Group::redraw();
}

void FragPanel::refresh_view() {
    // Sync the viewer (guarded so it only refits when the shown molecule changes -
    // hot-atom picks keep the zoom; swap-arming via :swap shows the preview).
    if (!host_) return;
    sync_viewer(false);
    update_mode_buttons();
    Fl_Group::redraw();
}

void FragPanel::mode_changed() {
    if (!host_) return;
    sync_viewer();          // fragment (merge/none) or lone atom (swap)
    update_mode_buttons();
    Fl_Group::redraw();
}

void FragPanel::sync_viewer(bool force) {
    if (!host_) return;
    Molecule* target = nullptr;
    if (host_->swap_pending) {
        // Swap only uses the element: the core builds the single-atom preview.
        single_atom_ = host_->swap_preview();
        if (!single_atom_.empty()) target = &single_atom_;
    } else if (!host_->fragment.empty()) {
        target = &host_->fragment;
    }
    // set_molecule refits the view; only do it when the shown molecule actually
    // changes, so toggling merge off (Esc) keeps the fragment's orientation.
    if (force || frag_view_->mol_ptr() != target) frag_view_->set_molecule(target);
    else frag_view_->redraw();
    mark_selection();
}

// Update the highlighted atoms without touching the view transform.
void FragPanel::mark_selection() {
    if (!host_) return;
    frag_view_->selection.clear();
    if (host_->swap_pending) {
        if (!single_atom_.empty()) frag_view_->selection.push_back(0);  // the lone atom
    } else if (!host_->fragment.empty()) {
        if (host_->hot_atom && *host_->hot_atom < host_->fragment.size())
            frag_view_->selection.push_back(*host_->hot_atom);
        if (host_->expendable_h && *host_->expendable_h < host_->fragment.size())
            frag_view_->selection.push_back(*host_->expendable_h);
    }
    frag_view_->redraw();
}

void FragPanel::draw() {
    Fl_Group::draw();
    if (!host_) return;

    const int vx = frag_view_->x(), vy = frag_view_->y();
    const int vw = frag_view_->w(), vh = frag_view_->h();

    // Faded placeholder inside the empty SMILES box.
    if (smiles_->value()[0] == '\0' && Fl::focus() != smiles_) {
        fl_font(FL_HELVETICA_ITALIC, 12);
        fl_color(theme::fl_rgb(theme::TEXT_DIM));
        fl_draw("SMILES / element...", smiles_->x() + 5, smiles_->y() + smiles_->h() - 7);
    }

    // Swap mode: the viewer shows the single-atom preview; just draw the banner.
    if (host_->swap_pending && !single_atom_.empty()) {
        fl_push_clip(vx, vy, vw, 18);
        fl_font(FL_COURIER_BOLD, 11);
        fl_color(theme::fl_rgb(theme::SELECTION_COLOR));
        fl_draw("swap", vx + 6, vy + 12);
        fl_pop_clip();
        return;
    }

    // :f with no fragment loaded -> full fragment name list over the viewer.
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

    // Mode banner across the top of the viewer.
    const char* banner = host_->add_pending ? "add" :
                         host_->swap_pending ? "swap" : host_->merge_pending ? "merge" : nullptr;
    if (banner) {
        fl_push_clip(vx, vy, vw, 18);
        fl_font(FL_COURIER_BOLD, 11);
        fl_color(theme::fl_rgb(theme::SELECTION_COLOR));
        fl_draw(banner, vx + 6, vy + 12);
        fl_pop_clip();
    }
    // Hot / expendable status along the bottom, colour-coded to the ring colours:
    // the hot atom in the selection colour, the removed atom in the removal colour.
    if (host_->hot_atom && *host_->hot_atom < host_->fragment.size()) {
        fl_font(FL_COURIER_BOLD, 11);
        int tx = vx + 6;
        const int ty = vy + vh - 6;
        auto seg = [&](uint32_t col, const char* s) {
            fl_color(theme::fl_rgb(col));
            fl_draw(s, tx, ty);
            tx += static_cast<int>(fl_width(s));
        };
        char b[32];
        const auto& ha = host_->fragment.atoms[*host_->hot_atom];
        snprintf(b, sizeof(b), "%s%d", ha.symbol.c_str(), *host_->hot_atom);
        seg(theme::TEXT_PRIMARY, b);              // C0 in normal text
        seg(theme::SELECTION_COLOR, " hot");      // "hot" in the selection colour
        if (host_->expendable_h && *host_->expendable_h < host_->fragment.size()) {
            const auto& ea = host_->fragment.atoms[*host_->expendable_h];
            snprintf(b, sizeof(b), "  %s%d", ea.symbol.c_str(), *host_->expendable_h);
            seg(theme::TEXT_PRIMARY, b);          // H8 in normal text
            seg(theme::HOT_ATOM_COLOR, " removed");  // "removed" in the removal colour
        }
    }
}

void FragPanel::retheme() {
    color(theme::fl_rgb(theme::BG_PANEL));
    smiles_->color(theme::fl_rgb(theme::BG_VIEWPORT));
    smiles_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    choice_->color(theme::fl_rgb(theme::BG_VIEWPORT));
    choice_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    update_mode_buttons();
    redraw();
}

void FragPanel::smiles_cb(Fl_Widget* w, void* data) {
    auto* p = static_cast<FragPanel*>(data);
    if (!p->host_) return;
    std::string s = static_cast<Fl_Input*>(w)->value();
    size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
    if (a == std::string::npos) return;
    s = s.substr(a, b - a + 1);
    // A bare element symbol -> :atom (robust for all elements); else -> :smi (SMILES).
    if (element_number(s) != 0) p->host_->execute_command(":atom " + s);
    else                        p->host_->execute_command(":smi " + s);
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
    if (p->host_->fragment.empty()) { p->host_->set_warning("Load a fragment first"); return; }
    if (p->host_->add_pending) {
        p->host_->add_pending = false;
        p->host_->set_status("Add mode off");
    } else {
        p->host_->add_pending = true;
        p->host_->merge_pending = false;
        p->host_->swap_pending = false;
        p->host_->set_status("Add mode - click the main view to place the fragment");
    }
    p->mode_changed();
}

void FragPanel::merge_cb(Fl_Widget*, void* data) {
    auto* p = static_cast<FragPanel*>(data);
    if (!p->host_) return;
    if (p->host_->fragment.empty()) { p->host_->set_warning("Load a fragment first"); return; }
    if (p->host_->merge_pending) {                 // toggle off if already active
        p->host_->merge_pending = false;
        p->host_->set_status("Merge mode off");
    } else {
        p->host_->merge_pending = true;
        p->host_->add_pending = false;
        p->host_->swap_pending = false;
        p->host_->set_status("Merge mode - click an atom in the main molecule");
    }
    p->mode_changed();
}

void FragPanel::swap_cb(Fl_Widget*, void* data) {
    auto* p = static_cast<FragPanel*>(data);
    if (!p->host_) return;
    if (p->host_->fragment.empty()) { p->host_->set_warning("Load a fragment first"); return; }
    if (p->host_->swap_pending) {                  // toggle off if already active
        p->host_->swap_pending = false;
        p->host_->set_status("Swap mode off");
    } else {
        p->host_->swap_pending = true;
        p->host_->add_pending = false;
        p->host_->merge_pending = false;
        p->host_->swap_element = p->host_->fragment.atoms[p->host_->hot_atom.value_or(0)].Z;
        p->host_->set_status(std::string("Swap mode - click a main atom to change it to ") +
                             element_symbol(p->host_->swap_element));
    }
    p->mode_changed();
}

void FragPanel::frag_view_cb(Fl_Widget*, void* data) {
    auto* p = static_cast<FragPanel*>(data);
    if (!p->host_) return;
    if (p->host_->swap_pending) return;  // lone atom is just a preview
    auto& sel = p->frag_view_->selection;
    if (sel.empty() || p->host_->fragment.empty()) return;

    p->host_->pick_frag_hot_atom(sel[0]);
    p->host_->merge_pending = true;   // clicking a fragment atom (re)activates merge
    p->host_->add_pending = false;
    p->host_->swap_pending = false;
    p->refresh_view();  // updates highlight + mode buttons, keeps the zoom

    auto& frag = p->host_->fragment;
    if (p->host_->hot_atom)
        p->host_->set_status(frag.atoms[*p->host_->hot_atom].symbol + std::to_string(*p->host_->hot_atom) +
                             " hot - Merge or Swap, then click the main molecule");
}

}  // namespace xyzedit
