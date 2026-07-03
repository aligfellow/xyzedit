#include "gui/sidebar.h"

#include <FL/Fl.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <string>

#include "core/app_host.h"
#include "core/help_text.h"
#include "core/keymap.h"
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
        int max_y = y() + h() - 2;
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
                // Word-wrap each line to the column width (continuations indented).
                std::string rem = line;
                bool first = true;
                while (!rem.empty()) {
                    int n = static_cast<int>(rem.size());
                    while (n > 1 && fl_width(rem.substr(0, n).c_str()) > L.col_w - 10) {
                        size_t sp = rem.rfind(' ', n - 1);
                        n = (sp != std::string::npos && sp > 0) ? static_cast<int>(sp) : n - 1;
                    }
                    if (hy + L.line_h > max_y) next_col();
                    if (hy + L.line_h > max_y) break;
                    fl_draw(rem.substr(0, n).c_str(), hx + (first ? 4 : 12), hy);
                    hy += L.line_h;
                    rem.erase(0, n);
                    while (!rem.empty() && rem[0] == ' ') rem.erase(rem.begin());
                    first = false;
                }
            }
        }
    }
};

// Name / description / author, centred.
class AboutBox : public Fl_Widget {
public:
    AboutBox(int x, int y, int w, int h) : Fl_Widget(x, y, w, h) {}
    void draw() override {
        fl_rectf(x(), y(), w(), h(), theme::fl_rgb(theme::BG_PANEL));
        const char* desc = "A lightweight, vim-style molecular editor for XYZ files.";
        const char* auth = "by Alister S. Goodfellow";
        int cx = x() + 10, W = w() - 20;

        fl_font(FL_HELVETICA, 12);
        int dw = W, dh = 0;   fl_measure(desc, dw, dh);   // wrapped size at width W
        int aw = W, ah = 0;   fl_measure(auth, aw, ah);
        const int title_h = 24, gap = 10;
        int total = title_h + gap + dh + 6 + ah;
        int cy = y() + std::max((h() - total) / 2, 6);

        fl_font(FL_HELVETICA_BOLD, 18);
        fl_color(theme::fl_rgb(theme::TEXT_PRIMARY));
        fl_draw("xyzedit", x(), cy, w(), title_h, FL_ALIGN_CENTER);
        cy += title_h + gap;

        fl_font(FL_HELVETICA, 12);
        fl_color(theme::fl_rgb(theme::TEXT_PRIMARY));
        fl_draw(desc, cx, cy, W, dh, FL_ALIGN_TOP | FL_ALIGN_CENTER | FL_ALIGN_WRAP);
        cy += dh + 6;
        fl_draw(auth, cx, cy, W, ah, FL_ALIGN_TOP | FL_ALIGN_CENTER | FL_ALIGN_WRAP);
    }
};

constexpr int HEADER_H = 22;
constexpr int TOOLS_H = 52;   // two rows of edit buttons

}  // namespace

Sidebar::Sidebar(int x, int y, int w, int h, AppHost* host, const std::string& fragments_dir,
                 std::function<void()> on_pref_change,
                 std::function<void(const std::string&)> on_set_theme,
                 std::function<void()> on_open,
                 std::function<void()> on_save,
                 std::function<void()> on_save_as,
                 std::function<void()> on_quit)
    : Fl_Group(x, y, w, h), host_(host) {
    box(FL_FLAT_BOX);
    color(theme::fl_rgb(theme::BG_PANEL));

    int py = y + HEADER_H;
    int ph = h - HEADER_H - TOOLS_H;

    header_ = new Fl_Box(x, y, w, HEADER_H, "Fragment");
    header_->box(FL_FLAT_BOX);
    header_->color(theme::fl_rgb(theme::BG_TOOLBAR));
    header_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    header_->labelfont(FL_HELVETICA_BOLD);
    header_->labelsize(12);
    header_->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);

    frag_panel_ = new FragPanel(x, py, w, ph, fragments_dir);
    frag_panel_->set_host(host_);
    file_panel_ = new FilePanel(x, py, w, ph, std::move(on_open), std::move(on_save),
                                std::move(on_save_as), std::move(on_quit));
    view_panel_ = new ViewPanel(x, py, w, ph, host_);
    prefs_ = new PreferencesPanel(x, py, w, ph, host_, std::move(on_pref_change), std::move(on_set_theme));
    optimise_panel_ = new OptimisePanel(x, py, w, ph, host_);
    help_box_ = new HelpBox(x, py, w, ph);
    about_box_ = new AboutBox(x, py, w, ph);
    panels_ = {frag_panel_, file_panel_, view_panel_, optimise_panel_, prefs_, help_box_, about_box_};

    tools_ = new Fl_Group(x, y + h - TOOLS_H, w, TOOLS_H);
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
            {"Grow", "Grow selection to bonded neighbours (g)"},
            {"Shrink", "Shrink selection (Shift+g)"},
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

    geo_ = new GeometryEditor(x, y + h - 28, w, 28, host_);
    geo_->hide();
    end();

    show_panel(frag_panel_, "Fragment");
    layout_children();
    layout_tools();
}

void Sidebar::show_panel(Fl_Widget* panel, const char* title) {
    for (Fl_Widget* p : panels_) {
        if (p == panel) p->show();
        else p->hide();
    }
    header_->copy_label(title);
    header_->redraw();
    redraw();
    current_title_ = title;
    if (on_panel_change_) on_panel_change_(current_title_);
}

void Sidebar::show_fragment() { show_panel(frag_panel_, "Fragment"); }
void Sidebar::show_help()     { show_panel(help_box_,   "Help"); }
void Sidebar::show_prefs()    { show_panel(prefs_,      "Preferences"); }
void Sidebar::show_view()     { view_panel_->sync(); show_panel(view_panel_, "View"); }
void Sidebar::show_files()    { show_panel(file_panel_, "Files"); }
void Sidebar::show_optimise() { show_panel(optimise_panel_, "Optimise"); }
void Sidebar::show_about()    { show_panel(about_box_, "About"); }

void Sidebar::resize(int x, int y, int w, int h) {
    Fl_Group::resize(x, y, w, h);
    layout_children();
}

namespace {
constexpr int GEO_H = 28;
// Gentle relaxation: gap/pad/height grow a little with the column width, not in
// proportion - just more breathing room at larger sizes.
int btn_gap(int gw) { return std::clamp(3 + (gw - 160) / 90, 3, 8); }
int btn_pad(int gw) { return btn_gap(gw) + 1; }
int btn_h(int gw)   { return std::clamp(24 + (gw - 160) / 70, 24, 32); }
}  // namespace

// Choose a column count so buttons stay a comfortable size and fill the width.
int Sidebar::tool_cols(int gw) const {
    return std::clamp((gw - 2 * btn_pad(gw)) / 56, 2, 4);
}

int Sidebar::tools_height(int gw) const {
    int n = static_cast<int>(buttons_.size());
    int cols = tool_cols(gw);
    int rows = std::max((n + cols - 1) / cols, 1);
    return 2 * btn_pad(gw) + rows * btn_h(gw) + (rows - 1) * btn_gap(gw);
}

void Sidebar::layout_children() {
    // Buttons grow into more rows on a narrow column so none are clipped; the
    // panel shrinks instead. The geometry editor only takes a strip when active.
    int gx = x(), gy = y(), gw = w(), gh = h();
    int th = tools_height(gw);
    int geo_h = geo_active_ ? GEO_H : 0;
    int py = gy + HEADER_H;
    int ph = std::max(gh - HEADER_H - th - geo_h, 20);
    header_->resize(gx, gy, gw, HEADER_H);
    for (Fl_Widget* p : panels_) p->resize(gx, py, gw, ph);
    tools_->resize(gx, py + ph, gw, th);
    geo_->resize(gx, py + ph + th, gw, GEO_H);
    layout_tools();
}

void Sidebar::refresh_geometry_editor(const std::vector<int>& sel) {
    bool valid = sel.size() >= 2 && sel.size() <= 4;
    if (valid) { geo_->set_target(sel); geo_->show(); }
    else geo_->hide();
    if (valid != geo_active_) { geo_active_ = valid; layout_children(); }
    redraw();
}

void Sidebar::layout_tools() {
    // Buttons fill the column in a grid; their font scales with their size.
    const int n = static_cast<int>(buttons_.size());
    if (n == 0) return;
    int gx = tools_->x(), gy = tools_->y(), gw = tools_->w();
    int cols = tool_cols(gw);
    int gap = btn_gap(gw), pad = btn_pad(gw), bh = btn_h(gw);
    int bw = (gw - 2 * pad - (cols - 1) * gap) / cols;
    int fs = std::clamp(std::min(bw / 3, bh / 2 + 2), 10, 15);
    for (int i = 0; i < n; ++i) {
        int r = i / cols, c = i % cols;
        buttons_[i]->resize(gx + pad + c * (bw + gap), gy + pad + r * (bh + gap), bw, bh);
        buttons_[i]->labelsize(fs);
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
    else if (lbl == "Bond") {
        if (sel.size() == 1) sb->host_->execute_command(":b " + std::to_string(sel[0]) + " *");
        else if (sel.size() == 2) sb->host_->execute_command(":b " + std::to_string(sel[0]) + " " + std::to_string(sel[1]));
        else sb->host_->set_warning("Select 1 atom (clear its bonds) or 2 (toggle bond)");
    }
    else if (lbl == "Edit") { if (need(sel.size() >= 2 && sel.size() <= 4, "Select 2-4 atoms for geometry edit"))
        sb->host_->set_status("Edit the distance/angle/torsion in the bar below the buttons"); }
    else if (lbl == "Grow") sb->host_->dispatch_action(InputAction::GrowSelection);
    else if (lbl == "Shrink") sb->host_->dispatch_action(InputAction::ShrinkSelection);
}

void Sidebar::retheme() {
    color(theme::fl_rgb(theme::BG_PANEL));
    header_->color(theme::fl_rgb(theme::BG_TOOLBAR));
    header_->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    tools_->color(theme::fl_rgb(theme::BG_VIEWPORT));
    for (auto* b : buttons_) {
        b->color(theme::fl_rgb(theme::BG_TOOLBAR));
        b->selection_color(theme::fl_rgb(theme::SELECTION_COLOR));
        b->labelcolor(theme::fl_rgb(theme::TEXT_PRIMARY));
    }
    frag_panel_->retheme();
    prefs_->retheme();
    view_panel_->retheme();
    file_panel_->retheme();
    optimise_panel_->retheme();
    geo_->retheme();
    redraw();
}

}  // namespace xyzedit
