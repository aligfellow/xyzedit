#include <catch2/catch_test_macros.hpp>

#include "core/app_host.h"
#include "core/view_state.h"

using namespace xyzedit;

namespace {
// Minimal concrete AppHost for exercising shared logic without a GUI.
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

// DMF-like fragment C(=O)N(C)C: 0=C(carbonyl), 1=O(terminal), 2=N, 3=C, 4=C.
void load_dmf(Molecule& f) {
    f.add_atom(6, 0.0, 0.0, 0.0);    // 0 C
    f.add_atom(8, 1.2, 0.0, 0.0);    // 1 O (terminal)
    f.add_atom(7, -0.7, 1.0, 0.0);   // 2 N
    f.add_atom(6, -0.2, 2.2, 0.0);   // 3 C
    f.add_atom(6, -2.1, 1.0, 0.0);   // 4 C
    f.add_bond(0, 1);
    f.add_bond(0, 2);
    f.add_bond(2, 3);
    f.add_bond(2, 4);
}
}  // namespace

TEST_CASE("pick_frag_hot_atom - terminal heavy atom is selectable as hot (#16)") {
    TestHost host;
    load_dmf(host.fragment);

    // Regression: clicking the terminal carbonyl O must make O ITSELF the hot atom.
    // Previously a terminal click set the parent (C) as hot, so O was unreachable by
    // mouse even though ":h 1" worked.
    host.pick_frag_hot_atom(1);
    REQUIRE(host.hot_atom.has_value());
    REQUIRE(*host.hot_atom == 1);
}

TEST_CASE("pick_frag_hot_atom - new atom sets hot, re-click cycles expendable") {
    TestHost host;
    load_dmf(host.fragment);

    // Clicking a heavy atom makes it hot; it has no terminal-H neighbour, so no
    // expendable is auto-picked.
    host.pick_frag_hot_atom(0);
    REQUIRE(host.hot_atom.has_value());
    REQUIRE(*host.hot_atom == 0);

    // Re-clicking the same hot atom cycles the expendable among its terminal
    // neighbours - here only O(1) is terminal.
    host.pick_frag_hot_atom(0);
    REQUIRE(*host.hot_atom == 0);
    REQUIRE(host.expendable_h.has_value());
    REQUIRE(*host.expendable_h == 1);
}
