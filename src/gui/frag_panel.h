#pragma once

#include <FL/Fl_Group.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Tile.H>

#include <string>

#include "gui/mol_viewport.h"

namespace xyzedit {

class AppHost;  // forward declare

// Fragment panel: a drag-resizable split with the fragment viewer on top and a
// scrollable, clickable list of the predefined fragments below. Reads
// fragment/hot_atom/expendable_h from AppHost.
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

    // Re-apply theme colours after a live theme change.
    void retheme();

    void draw() override;

private:
    AppHost* host_ = nullptr;
    Fl_Tile* tile_ = nullptr;
    MolViewport* frag_view_ = nullptr;
    Fl_Hold_Browser* frag_list_ = nullptr;
    std::string fragments_dir_;

    void populate_list();
    static void frag_view_cb(Fl_Widget*, void* data);
    static void frag_list_cb(Fl_Widget*, void* data);
};

}  // namespace xyzedit
