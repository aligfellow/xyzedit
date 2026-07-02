#include "gui/frag_panel.h"

#include <FL/Fl.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <cstdio>

#include "core/app_host.h"
#include "core/fragments.h"
#include "gui/theme.h"

namespace xyzedit {

FragPanel::FragPanel(int x, int y, int w, int h, const std::string& fragments_dir)
    : Fl_Group(x, y, w, h), fragments_dir_(fragments_dir) {
    box(FL_FLAT_BOX);
    color(theme::fl_rgb(theme::BG_PANEL));

    // Drag-resizable split: fragment viewer on top, fragment picker list below.
    int split = y + (h * 3) / 5;
    tile_ = new Fl_Tile(x, y, w, h);

    frag_view_ = new MolViewport(x, y, w, split - y);
    frag_view_->view.show_numbers = true;
    frag_view_->highlight_expendable = true;
    frag_view_->show_empty_text = false;
    frag_view_->callback(frag_view_cb, this);

    frag_list_ = new Fl_Hold_Browser(x, split, w, y + h - split);
    frag_list_->box(FL_FLAT_BOX);
    frag_list_->color(theme::fl_rgb(theme::BG_VIEWPORT));
    frag_list_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    frag_list_->selection_color(theme::fl_rgb(theme::SELECTION_COLOR));
    frag_list_->textsize(12);
    frag_list_->callback(frag_list_cb, this);
    // Flat scrollbar (no scheme gradient on the thumb).
    frag_list_->scrollbar.box(FL_FLAT_BOX);
    frag_list_->scrollbar.slider(FL_FLAT_BOX);
    frag_list_->scrollbar.color(theme::fl_rgb(theme::BG_PANEL));
    frag_list_->scrollbar.selection_color(theme::fl_rgb(theme::BG_TOOLBAR));

    tile_->end();
    resizable(tile_);
    end();

    populate_list();
}

void FragPanel::populate_list() {
    frag_list_->clear();
    auto names = list_fragments(fragments_dir_);
    std::sort(names.begin(), names.end());
    for (const auto& name : names) frag_list_->add(name.c_str());
}

void FragPanel::retheme() {
    color(theme::fl_rgb(theme::BG_PANEL));
    frag_list_->color(theme::fl_rgb(theme::BG_VIEWPORT));
    frag_list_->textcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    frag_list_->selection_color(theme::fl_rgb(theme::SELECTION_COLOR));
    frag_list_->scrollbar.color(theme::fl_rgb(theme::BG_PANEL));
    frag_list_->scrollbar.selection_color(theme::fl_rgb(theme::BG_TOOLBAR));
    redraw();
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
    Fl_Group::draw();  // draws the tile: viewer + list
    if (!host_) return;

    const int vx = frag_view_->x(), vy = frag_view_->y();
    const int vw = frag_view_->w(), vh = frag_view_->h();

    // Subtle divider between the viewer and the fragment list, so the drag point is visible.
    fl_color(theme::fl_rgb(theme::BG_TOOLBAR));
    fl_line(x() + 2, vy + vh, x() + w() - 2, vy + vh);

    if (host_->merge_pending && !host_->fragment.empty()) {
        // Plain-text merge banner across the top of the viewer, clipped to the panel.
        fl_push_clip(vx, vy, vw, 18);
        fl_font(FL_COURIER_BOLD, 11);
        fl_color(theme::fl_rgb(theme::SELECTION_COLOR));
        fl_draw("MERGE - click main mol (Esc)", vx + 6, vy + 12);
        fl_pop_clip();
    }

    if (host_->fragment.empty()) {
        fl_font(FL_COURIER, 12);
        fl_color(theme::fl_rgb(theme::TEXT_DIM));
        fl_draw("click a fragment below, or :smi / :atom", vx + 8, vy + vh / 2);
    } else if (host_->hot_atom && *host_->hot_atom < host_->fragment.size()) {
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
    (void)vw;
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

void FragPanel::frag_list_cb(Fl_Widget* w, void* data) {
    auto* p = static_cast<FragPanel*>(data);
    auto* br = static_cast<Fl_Hold_Browser*>(w);
    if (!p->host_) return;
    int line = br->value();
    if (line < 1) return;
    const char* name = br->text(line);
    if (name) p->host_->execute_command(std::string(":f ") + name);  // load like :f name
}

}  // namespace xyzedit
