#include "gui/frag_panel.h"

#include <FL/Fl.H>

#include <stdexcept>

#include "core/elements.h"
#include "core/fragments.h"
#include "core/hydrogens.h"
#ifdef HAS_RDKIT
#include "core/smiles.h"
#endif
#include "gui/theme.h"

namespace xyzedit {

FragPanel::FragPanel(int x, int y, int w, int h, const std::string& fragments_dir)
    : Fl_Group(x, y, w, h), fragments_dir_(fragments_dir) {
    box(FL_FLAT_BOX);
    color(theme::fl_rgb(theme::BG_PANEL));

    int cx = x + 8;
    int cw = w - 16;
    int cy = y + 4;

    title_ = new Fl_Box(cx, cy, cw, 20, "Fragment");
    title_->box(FL_FLAT_BOX);
    title_->color(theme::fl_rgb(theme::BG_PANEL));
    title_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    title_->labelfont(FL_COURIER_BOLD);
    title_->labelsize(12);
    title_->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    cy += 22;

    // Fragment viewport — click atoms to pick hot atom
    int view_h = h - 180;  // viewport fills panel minus controls below
    if (view_h < 80) view_h = 80;
    frag_view_ = new MolViewport(cx, cy, cw, view_h);
    frag_view_->show_numbers = true;
    frag_view_->highlight_expendable = true;
    frag_view_->callback(frag_view_cb, this);
    // 'd' key deletes selected atom from fragment (control hybridisation)
    frag_view_->on_key = [this](int key) {
        if (key == 'd' && !frag_view_->selection.empty() && !fragment.empty()) {
            int idx = frag_view_->selection.back();
            if (idx >= 0 && idx < fragment.size()) {
                fragment.remove_atom(idx);
                // Fix hot_atom index
                if (hot_atom == idx) hot_atom = -1;
                else if (hot_atom > idx) hot_atom--;
                frag_view_->selection.clear();
                update_fragment_view();
                update_hot_label();
                char buf[32];
                snprintf(buf, sizeof(buf), "Fragment: %d atoms", fragment.size());
                status_->copy_label(buf);
            }
        }
    };
    cy += view_h + 4;

    // SMILES input row
    smiles_input_ = new Fl_Input(cx, cy, cw - 48, 22, "");
    smiles_input_->box(FL_FLAT_BOX);
    smiles_input_->color(theme::fl_rgb(theme::BG_STATUSBAR));
    smiles_input_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    smiles_input_->textfont(FL_COURIER);
    smiles_input_->textsize(11);
    smiles_input_->when(FL_WHEN_ENTER_KEY);
    smiles_input_->callback(gen_cb, this);

    gen_btn_ = new Fl_Button(cx + cw - 44, cy, 44, 22, "Gen");
    gen_btn_->box(FL_FLAT_BOX);
    gen_btn_->color(theme::fl_rgb(theme::BG_TOOLBAR));
    gen_btn_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    gen_btn_->labelsize(11);
    gen_btn_->callback(gen_cb, this);
    cy += 26;

    // Library row
    lib_choice_ = new Fl_Choice(cx, cy, cw - 48, 22);
    lib_choice_->box(FL_FLAT_BOX);
    lib_choice_->color(theme::fl_rgb(theme::BG_STATUSBAR));
    lib_choice_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    lib_choice_->textfont(FL_COURIER);
    lib_choice_->textsize(11);

    load_btn_ = new Fl_Button(cx + cw - 44, cy, 44, 22, "Load");
    load_btn_->box(FL_FLAT_BOX);
    load_btn_->color(theme::fl_rgb(theme::BG_TOOLBAR));
    load_btn_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    load_btn_->labelsize(11);
    load_btn_->callback(load_cb, this);
    cy += 26;

    // Hot atom label (two lines)
    hot_label_ = new Fl_Box(cx, cy, cw, 30, "Click atom in fragment viewer");
    hot_label_->box(FL_NO_BOX);
    hot_label_->labelcolor(theme::fl_rgb(theme::TEXT_DIM));
    hot_label_->labelfont(FL_COURIER);
    hot_label_->labelsize(11);
    hot_label_->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_TOP);
    cy += 32;

    // Merge button
    merge_btn_ = new Fl_Button(cx, cy, cw, 24, "Merge at selected");
    merge_btn_->box(FL_FLAT_BOX);
    merge_btn_->color(theme::fl_rgb(theme::BG_TOOLBAR));
    merge_btn_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    merge_btn_->labelsize(12);
    merge_btn_->callback(merge_cb, this);
    cy += 28;

    // Status
    status_ = new Fl_Box(cx, cy, cw, 18, "");
    status_->box(FL_NO_BOX);
    status_->labelcolor(theme::fl_rgb(theme::TEXT_DIM));
    status_->labelfont(FL_COURIER);
    status_->labelsize(10);
    status_->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);

    end();
    set_fragments_dir(fragments_dir);
}

void FragPanel::set_fragments_dir(const std::string& dir) {
    fragments_dir_ = dir;
    frag_names_ = list_fragments(dir);
    lib_choice_->clear();
    for (const auto& name : frag_names_) {
        lib_choice_->add(name.c_str());
    }
    if (!frag_names_.empty()) lib_choice_->value(0);
}

void FragPanel::update_fragment_view() {
    if (fragment.empty()) {
        frag_view_->set_molecule(nullptr);
    } else {
        frag_view_->set_molecule(&fragment);
        // Highlight the hot atom
        frag_view_->selection.clear();
        if (hot_atom >= 0 && hot_atom < fragment.size()) {
            frag_view_->selection.push_back(hot_atom);
        }
        frag_view_->redraw();
    }
}

void FragPanel::auto_pick_expendable() {
    expendable_h = -1;
    if (hot_atom >= 0 && hot_atom < fragment.size() && fragment.atoms[hot_atom].Z != 1) {
        for (int nb : fragment.adj[hot_atom]) {
            if (fragment.atoms[nb].Z == 1 && fragment.adj[nb].size() == 1) {
                expendable_h = nb;
                break;
            }
        }
    }
}

std::vector<int>& FragPanel::frag_view_sel() {
    return frag_view_->selection;
}

void FragPanel::refresh_view() {
    update_fragment_view();
    update_hot_label();
    frag_view_->selection.clear();
    if (hot_atom >= 0) frag_view_->selection.push_back(hot_atom);
    if (expendable_h >= 0) frag_view_->selection.push_back(expendable_h);
    redraw();
}

void FragPanel::update_hot_label() {
    if (hot_atom >= 0 && hot_atom < fragment.size()) {
        char buf[80];
        if (expendable_h >= 0 && expendable_h < fragment.size()) {
            snprintf(buf, sizeof(buf), "%s%d attaches, H%d removed\nclick or :h to cycle",
                     fragment.atoms[hot_atom].symbol.c_str(), hot_atom, expendable_h);
        } else {
            snprintf(buf, sizeof(buf), "%s%d attaches (no H to remove)",
                     fragment.atoms[hot_atom].symbol.c_str(), hot_atom);
        }
        hot_label_->copy_label(buf);
    } else {
        hot_label_->copy_label("Click atom in fragment viewer");
    }
}

void FragPanel::load_from_smiles() {
    const char* smi = smiles_input_->value();
    if (!smi || smi[0] == '\0') {
        status_->copy_label("Enter a SMILES string");
        status_->labelcolor(theme::fl_rgb(0xFF4444));
        return;
    }
    bool smi_ok = false;
#ifdef HAS_RDKIT
    try {
        fragment = smiles_to_mol(smi);
        smi_ok = true;
    } catch (...) {}
#endif
    if (!smi_ok) {
        // SMILES failed or no RDKit — try as element symbol
        int Z = element_number(smi);
        if (Z == 0) {
            status_->copy_label(
#ifdef HAS_RDKIT
                "Invalid SMILES or element symbol"
#else
                "No RDKit — use element symbol or load XYZ fragment"
#endif
            );
            status_->labelcolor(theme::fl_rgb(0xFF4444));
            redraw();
            return;
        }
        // Build saturated atom geometrically (no RDKit needed)
        fragment = Molecule{};
        fragment.add_atom(Z, 0, 0, 0);
        // Add H to fill valence — gives CH4, NH3, H2O, etc.
        add_hydrogens_geom(fragment, {0});  // adds 1
        // Keep adding until valence is full
        auto get_val = [](int z) -> int {
            switch (z) {
                case 1: return 1; case 5: return 3; case 6: return 4;
                case 7: return 3; case 8: return 2; case 9: return 1;
                case 14: return 4; case 15: return 3; case 16: return 2;
                case 17: return 1; case 35: return 1; case 53: return 1;
                default: return 0;
            }
        };
        int target_h = get_val(Z);
        while (static_cast<int>(fragment.adj[0].size()) < target_h) {
            add_hydrogens_geom(fragment, {0});
        }
    }
    hot_atom = 0;
    for (int i = 0; i < fragment.size(); ++i) {
        if (fragment.atoms[i].Z != 1) { hot_atom = i; break; }
    }
    auto_pick_expendable();
    update_hot_label();
    update_fragment_view();
    // Show expendable H in viewer
    frag_view_->selection.clear();
    frag_view_->selection.push_back(hot_atom);
    if (expendable_h >= 0) frag_view_->selection.push_back(expendable_h);
    status_->copy_label("Click atom in main mol to merge");
    status_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    if (on_interaction) on_interaction();  // deselect main tool
    if (on_fragment_loaded) on_fragment_loaded();
    if (on_hot_atom_picked) on_hot_atom_picked();
    redraw();
}

void FragPanel::load_from_library() {
    int idx = lib_choice_->value();
    if (idx < 0 || idx >= static_cast<int>(frag_names_.size())) {
        status_->copy_label("No fragment selected");
        return;
    }
    std::string path = fragments_dir_ + "/" + frag_names_[idx] + ".xyz";
    try {
        fragment = load_fragment(path);
        hot_atom = 0;
        auto_pick_expendable();
        update_hot_label();
        update_fragment_view();
        frag_view_->selection.clear();
        frag_view_->selection.push_back(hot_atom);
        if (expendable_h >= 0) frag_view_->selection.push_back(expendable_h);
        status_->copy_label("Click atom in main mol to merge");
        status_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
        if (on_interaction) on_interaction();
        if (on_fragment_loaded) on_fragment_loaded();
        if (on_hot_atom_picked) on_hot_atom_picked();
    } catch (const std::exception& e) {
        status_->copy_label(e.what());
        status_->labelcolor(theme::fl_rgb(0xFF4444));
    }
    redraw();
}

void FragPanel::frag_view_cb(Fl_Widget*, void* data) {
    auto* p = static_cast<FragPanel*>(data);
    auto& sel = p->frag_view_->selection;
    if (sel.empty() || p->fragment.empty()) return;

    int clicked = sel[0];

    if (p->fragment.atoms[clicked].Z == 1 && p->fragment.adj[clicked].size() == 1) {
        // Clicked a terminal H: set its parent as hot, this H as expendable
        int parent = p->fragment.adj[clicked][0];
        p->hot_atom = parent;
        p->expendable_h = clicked;
    } else if (clicked == p->hot_atom) {
        // Clicking the same heavy atom: cycle through its terminal H
        std::vector<int> term_h;
        for (int nb : p->fragment.adj[clicked]) {
            if (p->fragment.atoms[nb].Z == 1 && p->fragment.adj[nb].size() == 1)
                term_h.push_back(nb);
        }
        if (!term_h.empty()) {
            int cur = -1;
            for (int i = 0; i < static_cast<int>(term_h.size()); ++i) {
                if (term_h[i] == p->expendable_h) { cur = i; break; }
            }
            p->expendable_h = term_h[(cur + 1) % term_h.size()];
        }
    } else {
        // Clicking a different heavy atom: set as hot, auto-pick first H
        p->hot_atom = clicked;
        p->auto_pick_expendable();
    }

    p->update_hot_label();
    // Highlight: hot atom selected, expendable H also selected (shown with ring)
    sel.clear();
    sel.push_back(p->hot_atom);
    if (p->expendable_h >= 0) sel.push_back(p->expendable_h);
    p->frag_view_->redraw();
    p->status_->copy_label("Select atom in main mol to merge");
    p->status_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    if (p->on_interaction) p->on_interaction();
    if (p->on_hot_atom_picked) p->on_hot_atom_picked();
}

void FragPanel::gen_cb(Fl_Widget*, void* data) {
    static_cast<FragPanel*>(data)->load_from_smiles();
}

void FragPanel::load_cb(Fl_Widget*, void* data) {
    static_cast<FragPanel*>(data)->load_from_library();
}

void FragPanel::merge_cb(Fl_Widget*, void* data) {
    auto* p = static_cast<FragPanel*>(data);
    if (p->on_merge) p->on_merge();
}

}  // namespace xyzedit
