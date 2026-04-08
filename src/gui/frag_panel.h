#pragma once

#include <FL/Fl_Group.H>

#include <string>

#include "gui/mol_viewport.h"

namespace xyzedit {

class AppHost;  // forward declare

// Fragment viewport panel. Reads fragment/hot_atom/expendable_h from AppHost.
class FragPanel : public Fl_Group {
public:
    FragPanel(int x, int y, int w, int h, const std::string& fragments_dir);

    void set_host(AppHost* host) { host_ = host; }

    // Called by AppHost when new fragment data is loaded (resets viewport zoom/center)
    void load_fragment_view();

    // Called by AppHost when hot atom changes (updates selection rings only)
    void refresh_view();

    // Sync atom index display with main viewport
    void set_show_numbers(bool v) { frag_view_->view.show_numbers = v; frag_view_->redraw(); }

    void draw() override;

private:
    AppHost* host_ = nullptr;
    MolViewport* frag_view_;
    std::string fragments_dir_;

    static void frag_view_cb(Fl_Widget*, void* data);
};

}  // namespace xyzedit
