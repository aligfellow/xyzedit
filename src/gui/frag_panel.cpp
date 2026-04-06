#include "gui/frag_panel.h"

#include <FL/Fl.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <cmath>

#include "core/app_host.h"
#include "core/fragments.h"
#include "gui/theme.h"

namespace xyzedit {

FragPanel::FragPanel(int x, int y, int w, int h, const std::string& fragments_dir)
    : Fl_Group(x, y, w, h), fragments_dir_(fragments_dir) {
    box(FL_FLAT_BOX);
    color(theme::fl_rgb(theme::BG_PANEL));

    frag_view_ = new MolViewport(x, y, w, h);
    frag_view_->show_numbers = true;
    frag_view_->highlight_expendable = true;
    frag_view_->show_empty_text = false;
    frag_view_->callback(frag_view_cb, this);

    frag_view_->on_key = [this](int key) {
        if (!host_ || host_->fragment.empty()) return;
        if (key == 'd' && !frag_view_->selection.empty()) {
            int idx = frag_view_->selection.back();
            if (idx >= 0 && idx < host_->fragment.size()) {
                host_->fragment.remove_atom(idx);
                if (host_->hot_atom == idx) host_->hot_atom = -1;
                else if (host_->hot_atom > idx) host_->hot_atom--;
                if (host_->expendable_h == idx) host_->expendable_h = -1;
                else if (host_->expendable_h > idx) host_->expendable_h--;
                frag_view_->selection.clear();
                load_fragment_view();
            }
        }
    };

    end();
}

void FragPanel::load_fragment_view() {
    if (!host_) return;
    if (host_->fragment.empty()) {
        frag_view_->set_molecule(nullptr);
    } else {
        frag_view_->set_molecule(&host_->fragment);
    }
    refresh_view();
}

void FragPanel::refresh_view() {
    if (!host_) return;
    frag_view_->selection.clear();
    if (!host_->fragment.empty()) {
        if (host_->hot_atom >= 0 && host_->hot_atom < host_->fragment.size())
            frag_view_->selection.push_back(host_->hot_atom);
        if (host_->expendable_h >= 0 && host_->expendable_h < host_->fragment.size())
            frag_view_->selection.push_back(host_->expendable_h);
    }
    frag_view_->redraw();
    Fl_Group::redraw();
}

void FragPanel::draw() {
    Fl_Group::draw();
    if (!host_) return;

    if (host_->fragment.empty()) {
        if (host_->show_frag_list) {
            auto names = list_fragments(fragments_dir_);
            int fsz = std::clamp(w() / 18, 10, 16);
            int flh = fsz + 4;
            int max_rows = std::max((h() - 12) / flh, 1);
            int ncols = std::max((static_cast<int>(names.size()) + max_rows - 1) / max_rows, 1);
            int col_w = (w() - 16) / ncols;
            fl_font(FL_COURIER, fsz);
            fl_color(theme::fl_rgb(theme::TEXT_DIM));
            for (int i = 0; i < static_cast<int>(names.size()); ++i) {
                int col = i / max_rows, row = i % max_rows;
                int fx = x() + 8 + col * col_w;
                int fy = y() + fsz + 6 + row * flh;
                if (fx >= x() + w()) break;
                fl_draw(names[i].c_str(), fx, fy);
            }
        } else {
            fl_font(FL_COURIER, std::clamp(w() / 14, 12, 18));
            fl_color(theme::fl_rgb(theme::TEXT_DIM));
            fl_draw(":smi :atom :f", x() + 8, y() + h() / 2);
        }
    } else if (host_->hot_atom >= 0 && host_->hot_atom < host_->fragment.size()) {
        char buf[64];
        if (host_->expendable_h >= 0)
            snprintf(buf, sizeof(buf), "%s%d hot  H%d removed",
                     host_->fragment.atoms[host_->hot_atom].symbol.c_str(),
                     host_->hot_atom, host_->expendable_h);
        else
            snprintf(buf, sizeof(buf), "%s%d hot",
                     host_->fragment.atoms[host_->hot_atom].symbol.c_str(), host_->hot_atom);
        fl_font(FL_COURIER, 11);
        fl_color(theme::fl_rgb(theme::TEXT_DIM));
        fl_draw(buf, x() + 6, y() + h() - 6);
    }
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
    p->host_->set_status("Click atom in main mol to merge");
}

}  // namespace xyzedit
