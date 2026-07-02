#pragma once

#include <FL/Fl_Button.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Tabs.H>

#include <functional>
#include <string>
#include <vector>

#include "gui/frag_panel.h"

namespace xyzedit {

class AppHost;

// The right-hand column: a tabbed panel (Fragment | Help) with a persistent
// edit-button strip along the bottom. Owns its own layout and theming; it lays
// its children out whenever it is resized, so the App just positions the Sidebar.
class Sidebar : public Fl_Group {
public:
    // on_edit_geometry is invoked for the "Edit" button (2-4 atom selection); the
    // App wires it to prefill the command bar. All other buttons and the fragment
    // list dispatch through AppHost::execute_command.
    Sidebar(int x, int y, int w, int h, AppHost* host, const std::string& fragments_dir,
            std::function<void(const std::vector<int>&)> on_edit_geometry);

    void retheme();
    FragPanel* frag_panel() { return frag_panel_; }
    void show_fragment_tab();
    void show_help_tab();
    void set_show_numbers(bool v) { frag_panel_->set_show_numbers(v); }

    void resize(int x, int y, int w, int h) override;

private:
    AppHost* host_ = nullptr;
    std::function<void(const std::vector<int>&)> on_edit_geometry_;

    Fl_Tabs* tabs_ = nullptr;
    FragPanel* frag_panel_ = nullptr;
    Fl_Widget* help_box_ = nullptr;
    Fl_Group* tools_ = nullptr;
    std::vector<Fl_Button*> buttons_;

    void layout_children();
    void layout_tools();
    static void btn_cb(Fl_Widget* w, void* data);
};

}  // namespace xyzedit
