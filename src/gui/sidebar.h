#pragma once

#include <FL/Fl_Button.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Tabs.H>

#include <functional>
#include <string>
#include <vector>

#include "gui/frag_panel.h"
#include "gui/preferences.h"

namespace xyzedit {

class AppHost;

// The right-hand column: a tabbed panel (Fragment | Help | Prefs) with a
// persistent edit-button strip along the bottom. Owns its own layout and
// theming; it lays its children out whenever it is resized, so the App just
// positions the Sidebar.
class Sidebar : public Fl_Group {
public:
    // on_edit_geometry -> "Edit" button prefills the command bar. on_pref_change
    // redraws the viewport when a preference slider moves; on_set_theme switches
    // theme. All other buttons dispatch through AppHost::execute_command.
    Sidebar(int x, int y, int w, int h, AppHost* host, const std::string& fragments_dir,
            std::function<void(const std::vector<int>&)> on_edit_geometry,
            std::function<void()> on_pref_change,
            std::function<void(const std::string&)> on_set_theme);

    void retheme();
    FragPanel* frag_panel() { return frag_panel_; }
    void show_fragment_tab();
    void show_help_tab();
    void show_prefs_tab();
    void set_show_numbers(bool v) { frag_panel_->set_show_numbers(v); }

    void resize(int x, int y, int w, int h) override;

private:
    AppHost* host_ = nullptr;
    std::function<void(const std::vector<int>&)> on_edit_geometry_;

    Fl_Tabs* tabs_ = nullptr;
    FragPanel* frag_panel_ = nullptr;
    Fl_Widget* help_box_ = nullptr;
    PreferencesPanel* prefs_ = nullptr;
    Fl_Group* tools_ = nullptr;
    std::vector<Fl_Button*> buttons_;

    void layout_children();
    void layout_tools();
    static void btn_cb(Fl_Widget* w, void* data);
};

}  // namespace xyzedit
