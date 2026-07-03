#include <catch2/catch_test_macros.hpp>

#include "core/app_host.h"
#include "core/view_state.h"

using namespace xyzedit;

namespace {
struct TestHost : public AppHost {
    ViewState view;
    std::vector<int> sel;
    void set_status(const std::string&) override {}
    void set_warning(const std::string&) override {}
    void update_title() override {}
    void set_selection(const std::vector<int>& s) override { sel = s; }
    std::vector<int> get_selection() override { return sel; }
    void clear_selection() override { sel.clear(); }
    void quit() override {}
    void start_optimization(bool, XtbMethod, int, int, const std::string&, int) override {}
    ViewState& get_view() override { return view; }
    void do_redraw() override {}
};
}  // namespace

TEST_CASE("swap - :swap X with a selection swaps in place, no mode armed") {
    TestHost host;
    host.mol.add_atom(6, 0, 0, 0);
    host.mol.add_atom(1, 1, 0, 0);
    host.sel = {1};

    host.execute_command(":swap O");

    REQUIRE(host.mol.atoms[1].Z == 8);
    REQUIRE_FALSE(host.swap_pending);
}

TEST_CASE("swap - :swap X without a selection arms swap mode + single-atom preview") {
    TestHost host;
    host.mol.add_atom(6, 0, 0, 0);
    host.sel.clear();

    host.execute_command(":swap N");

    REQUIRE(host.swap_pending);
    REQUIRE(host.swap_element == 7);

    Molecule preview = host.swap_preview();
    REQUIRE(preview.size() == 1);
    REQUIRE(preview.atoms[0].Z == 7);

    // Clicking an atom while armed swaps its element and stays armed.
    host.handle_atom_click(0);
    REQUIRE(host.mol.atoms[0].Z == 7);
    REQUIRE(host.swap_pending);
}
