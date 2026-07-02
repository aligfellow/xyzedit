#include "gui/sidebar.h"

#include <FL/Fl.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <string>

#include "core/app_host.h"
#include "core/help_text.h"
#include "gui/theme.h"

namespace xyzedit {

namespace {

// Command/key cheat sheet, rendered in two adaptive columns from help_model().
class HelpBox : public Fl_Widget {
public:
    HelpBox(int x, int y, int w, int h) : Fl_Widget(x, y, w, h) {}
    void draw() override {
        fl_rectf(x(), y(), w(), h(), theme::fl_rgb(theme::BG_PANEL));

        auto L = compute_help_layout(w(), h() - 8);
        int max_y = y() + h() - 18;  // reserve a line for the about footer
        int base_x = x() + 6;
        int hx = base_x;
        int hy = y() + L.head_sz + 2;
        int col = 0;
        auto next_col = [&]() {
            if (col == 0) { col = 1; hx = base_x + L.col_w; hy = y() + L.head_sz + 2; }
        };

        uint32_t body_col = ((theme::TEXT_PRIMARY & 0xFEFEFE) >> 1) +
                            ((theme::TEXT_DIM & 0xFEFEFE) >> 1);

        const auto& sections = help_model();
        for (size_t s = 0; s < sections.size(); ++s) {
            if (s > 0) hy += 3;
            if (hy + L.head_line_h + L.line_h > max_y) next_col();
            if (hy + L.head_line_h > max_y) continue;

            fl_font(FL_COURIER_BOLD, L.head_sz);
            fl_color(theme::fl_rgb(theme::TEXT_PRIMARY));
            fl_draw(sections[s].heading.c_str(), hx, hy);
            hy += L.head_line_h;

            fl_font(FL_COURIER, L.body_sz);
            fl_color(theme::fl_rgb(body_col));
            for (const auto& line : sections[s].lines) {
                if (hy + L.line_h > max_y) next_col();
                if (hy + L.line_h > max_y) break;
                fl_draw(line.c_str(), hx + 4, hy);
                hy += L.line_h;
            }
        }

        // About footer.
        fl_font(FL_COURIER, 10);
        fl_color(theme::fl_rgb(theme::TEXT_DIM));
        fl_draw("xyzedit - a vim-style XYZ editor - by Alister S. Goodfellow",
                x() + 6, y() + h() - 5);
    }
};

constexpr int TOOLS_H = 52;   // two rows of edit buttons
constexpr int TABH = 24;

}  // namespace

Sidebar::Sidebar(int x, int y, int w, int h, AppHost* host, const std::string& fragments_dir,
                 std::function<void(const std::vector<int>&)> on_edit_geometry,
                 std::function<void()> on_pref_change,
                 std::function<void(const std::string&)> on_set_theme)
    : Fl_Group(x, y, w, h), host_(host), on_edit_geometry_(std::move(on_edit_geometry)) {
    box(FL_FLAT_BOX);
    color(theme::fl_rgb(theme::BG_PANEL));

    int tabs_h = h - TOOLS_H;
    int body_y = y + TABH, body_h = tabs_h - TABH;
    int tools_y = y + tabs_h;

    tabs_ = new Fl_Tabs(x, y, w, tabs_h);
    tabs_->box(FL_FLAT_BOX);
    tabs_->color(theme::fl_rgb(theme::BG_TOOLBAR));
    tabs_->selection_color(theme::fl_rgb(theme::BG_PANEL));
    tabs_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    tabs_->labelsize(12);
    {
        frag_panel_ = new FragPanel(x, body_y, w, body_h, fragments_dir);
        frag_panel_->label("Frag");
        frag_panel_->set_host(host_);

        help_box_ = new HelpBox(x, body_y, w, body_h);
        help_box_->label("Help");

        prefs_ = new PreferencesPanel(x, body_y, w, body_h,
                                      std::move(on_pref_change), std::move(on_set_theme));
        prefs_->label("Prefs");
    }
    tabs_->end();
    tabs_->value(frag_panel_);

    tools_ = new Fl_Group(x, tools_y, w, TOOLS_H);
    tools_->box(FL_FLAT_BOX);
    tools_->color(theme::fl_rgb(theme::BG_VIEWPORT));
    {
        struct ToolButton { const char* label; const char* tip; };
        static const ToolButton TOOLBAR[] = {
            {"+H",   "Add hydrogen to selection (:ah)"},
            {"-H",   "Remove hydrogen from selection (:dh)"},
            {"Del",  "Delete selected atoms (:del)"},
            {"Inv",  "Invert stereocenter at first selected atom (:inv)"},
            {"Bond", "Toggle bond between 2 selected atoms (:b)"},
            {"Edit", "Set distance/angle/torsion of 2-4 selected atoms"},
        };
        for (const auto& tb : TOOLBAR) {
            auto* b = new Fl_Button(0, 0, 10, 10, tb.label);
            b->box(FL_RFLAT_BOX);
            b->down_box(FL_RFLAT_BOX);
            b->color(theme::fl_rgb(theme::BG_TOOLBAR));
            b->selection_color(theme::fl_rgb(theme::SELECTION_COLOR));
            b->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
            b->labelsize(11);
            b->tooltip(tb.tip);
            b->callback(btn_cb, this);
            buttons_.push_back(b);
        }
    }
    tools_->end();
    end();
    layout_tools();
}

void Sidebar::resize(int x, int y, int w, int h) {
    Fl_Group::resize(x, y, w, h);
    layout_children();
}

void Sidebar::layout_children() {
    int gx = x(), gy = y(), gw = w(), gh = h();
    int tabs_h = gh - TOOLS_H;
    int body_y = gy + TABH, body_h = tabs_h - TABH;
    int tools_y = gy + tabs_h;
    tabs_->resize(gx, gy, gw, tabs_h);
    frag_panel_->resize(gx, body_y, gw, body_h);
    help_box_->resize(gx, body_y, gw, body_h);
    prefs_->resize(gx, body_y, gw, body_h);
    tools_->resize(gx, tools_y, gw, TOOLS_H);
    layout_tools();
}

void Sidebar::layout_tools() {
    // Fixed-size buttons packed top-left in a grid (wraps to a second row when
    // the column is narrow), rather than stretched to fill the width.
    const int n = static_cast<int>(buttons_.size());
    if (n == 0) return;
    int gx = tools_->x(), gy = tools_->y(), gw = tools_->w();
    const int bw = 44, bh = 22, gap = 3, pad = 4;
    int cols = std::max((gw - 2 * pad + gap) / (bw + gap), 1);
    for (int i = 0; i < n; ++i) {
        int r = i / cols, c = i % cols;
        buttons_[i]->resize(gx + pad + c * (bw + gap), gy + pad + r * (bh + gap), bw, bh);
    }
}

void Sidebar::btn_cb(Fl_Widget* w, void* data) {
    auto* sb = static_cast<Sidebar*>(data);
    std::string lbl = w->label() ? w->label() : "";
    auto sel = sb->host_->get_selection();

    auto need = [&](bool ok, const char* msg) {
        if (!ok) sb->host_->set_warning(msg);
        return ok;
    };
    auto with_sel = [&](const char* verb) {
        std::string cmd = verb;
        for (int i : sel) cmd += " " + std::to_string(i);
        sb->host_->execute_command(cmd);
    };

    if (lbl == "+H") { if (need(!sel.empty(), "Select atom(s) first")) with_sel(":ah"); }
    else if (lbl == "-H") { if (need(!sel.empty(), "Select atom(s) first")) with_sel(":dh"); }
    else if (lbl == "Del") { if (need(!sel.empty(), "Select atom(s) first")) with_sel(":del"); }
    else if (lbl == "Inv") { if (need(!sel.empty(), "Select a stereocenter"))
        sb->host_->execute_command(":inv " + std::to_string(sel[0])); }
    else if (lbl == "Bond") { if (need(sel.size() == 2, "Select exactly 2 atoms"))
        sb->host_->execute_command(":b " + std::to_string(sel[0]) + " " + std::to_string(sel[1])); }
    else if (lbl == "Edit") { if (need(sel.size() >= 2 && sel.size() <= 4, "Select 2-4 atoms for geometry edit"))
        sb->on_edit_geometry_(sel); }
}

void Sidebar::retheme() {
    color(theme::fl_rgb(theme::BG_PANEL));
    tabs_->color(theme::fl_rgb(theme::BG_TOOLBAR));
    tabs_->selection_color(theme::fl_rgb(theme::BG_PANEL));
    tabs_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    tools_->color(theme::fl_rgb(theme::BG_VIEWPORT));
    for (auto* b : buttons_) {
        b->color(theme::fl_rgb(theme::BG_TOOLBAR));
        b->selection_color(theme::fl_rgb(theme::SELECTION_COLOR));
        b->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    }
    frag_panel_->retheme();
    prefs_->retheme();
    redraw();
}

void Sidebar::show_fragment_tab() { tabs_->value(frag_panel_); tabs_->redraw(); }
void Sidebar::show_help_tab()     { tabs_->value(help_box_);   tabs_->redraw(); }
void Sidebar::show_prefs_tab()    { tabs_->value(prefs_);      tabs_->redraw(); }

}  // namespace xyzedit
