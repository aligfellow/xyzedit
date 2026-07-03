#pragma once

#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Group.H>

#include <functional>
#include <string>
#include <vector>

#include "gui/file_panel.h"
#include "gui/frag_panel.h"
#include "gui/geometry_editor.h"
#include "gui/optimise_panel.h"
#include "gui/preferences.h"
#include "gui/view_panel.h"

namespace xyzedit {

class AppHost;

// The right-hand column. One panel is shown at a time (Fragment / Files / View /
// Preferences / Help), selected from the menu bar; a single header names it.
// A persistent edit-button strip sits along the bottom. Self-laying-out.
class Sidebar : public Fl_Group {
public:
    Sidebar(int x, int y, int w, int h, AppHost* host, const std::string& fragments_dir,
            std::function<void()> on_pref_change,
            std::function<void(const std::string&)> on_set_theme,
            std::function<void()> on_open,
            std::function<void()> on_save,
            std::function<void()> on_save_as,
            std::function<void()> on_quit);

    void retheme();
    FragPanel* frag_panel() { return frag_panel_; }
    // Notified with the panel title whenever the shown panel changes (menu click or
    // programmatic), so the menu bar can mark the active item.
    void set_on_panel_change(std::function<void(const std::string&)> f) { on_panel_change_ = std::move(f); }
    const std::string& current_panel_title() const { return current_title_; }
    void refresh_geometry_editor(const std::vector<int>& sel);  // re-target or hide on selection change

    void show_fragment();
    void show_help();
    void show_prefs();
    void show_view();
    void show_files();
    void show_optimise();
    void show_about();
    void set_show_numbers(bool v) { frag_panel_->set_show_numbers(v); }

    void resize(int x, int y, int w, int h) override;

private:
    AppHost* host_ = nullptr;
    std::function<void(const std::string&)> on_panel_change_;
    std::string current_title_;

    Fl_Box* header_ = nullptr;
    FragPanel* frag_panel_ = nullptr;
    Fl_Widget* help_box_ = nullptr;
    PreferencesPanel* prefs_ = nullptr;
    ViewPanel* view_panel_ = nullptr;
    FilePanel* file_panel_ = nullptr;
    OptimisePanel* optimise_panel_ = nullptr;
    Fl_Widget* about_box_ = nullptr;
    std::vector<Fl_Widget*> panels_;

    Fl_Group* tools_ = nullptr;
    std::vector<Fl_Button*> buttons_;
    GeometryEditor* geo_ = nullptr;
    bool geo_active_ = false;   // shown only while a 2-4 atom selection exists

    void show_panel(Fl_Widget* panel, const char* title);
    int tool_cols(int w) const;
    int tools_height(int w) const;
    void layout_children();
    void layout_tools();
    static void btn_cb(Fl_Widget* w, void* data);
};

}  // namespace xyzedit
