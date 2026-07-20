#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "core/app_host.h"
#include "core/view_state.h"

using namespace xyzedit;
using Catch::Matchers::WithinAbs;

namespace {
struct TestHost : public AppHost {
    ViewState view;
    std::vector<int> sel;
    std::string last_status, last_warning;

    void set_status(const std::string& s) override { last_status = s; }
    void set_warning(const std::string& s) override { last_warning = s; }
    void update_title() override {}
    void set_selection(const std::vector<int>& s) override { sel = s; }
    std::vector<int> get_selection() override { return sel; }
    void clear_selection() override { sel.clear(); }
    void quit() override {}
    void start_optimization(bool, XtbMethod, int, int, const std::string&, int) override {}
    ViewState& get_view() override { return view; }
    void do_redraw() override {}
};

void load_water_fragment(TestHost& host) {
    host.fragment.add_atom(8, 0.0, 0.0, 0.0);
    host.fragment.add_atom(1, 1.0, 0.0, 0.0);
    host.fragment.add_bond(0, 1);
}
}  // namespace

TEST_CASE(":add x y z appends a disconnected fragment at exact coordinates") {
    TestHost host;
    host.mol.add_atom(6, 0.0, 0.0, 0.0);
    load_water_fragment(host);

    host.execute_command(":add 10 -2 3");

    REQUIRE(host.mol.size() == 3);
    REQUIRE(host.mol.adj[0].empty());
    REQUIRE(host.mol.has_bond(1, 2));
    double cx, cy, cz;
    Molecule placed;
    placed.add_atom(host.mol.atoms[1].Z, host.mol.atoms[1].x,
                    host.mol.atoms[1].y, host.mol.atoms[1].z);
    placed.add_atom(host.mol.atoms[2].Z, host.mol.atoms[2].x,
                    host.mol.atoms[2].y, host.mol.atoms[2].z);
    placed.centroid(cx, cy, cz);
    REQUIRE_THAT(cx, WithinAbs(10.0, 1e-12));
    REQUIRE_THAT(cy, WithinAbs(-2.0, 1e-12));
    REQUIRE_THAT(cz, WithinAbs(3.0, 1e-12));
    REQUIRE(host.sel == std::vector<int>{1, 2});

    host.do_undo();
    REQUIRE(host.mol.size() == 1);
}

TEST_CASE(":add arms placement mode without changing the molecule") {
    TestHost host;
    host.mol.add_atom(6, 0.0, 0.0, 0.0);
    load_water_fragment(host);
    host.merge_pending = true;

    host.execute_command(":add");

    REQUIRE(host.mol.size() == 1);
    REQUIRE(host.add_pending);
    REQUIRE_FALSE(host.merge_pending);
    REQUIRE_FALSE(host.swap_pending);
}

TEST_CASE("add mode click places on the rotated view plane and preserves the camera") {
    TestHost host;
    host.mol.add_atom(6, 0.0, 0.0, 0.0);
    load_water_fragment(host);
    host.view.update_center(host.mol);
    host.view.rotation = Mat3::rotation_z(0.5 * M_PI);
    host.view.zoom = 100.0;
    host.view.pan_x = 20.0;
    host.view.pan_y = -10.0;
    host.execute_command(":add");

    // The click is one Angstrom to the right of the panned screen centre.
    auto result = host.handle_atom_click(-1, 520, 290);

    REQUIRE(result.action == AppHost::ClickAction::ADDED);
    REQUIRE(host.mol.size() == 3);
    double cx = (host.mol.atoms[1].x + host.mol.atoms[2].x) / 2.0;
    double cy = (host.mol.atoms[1].y + host.mol.atoms[2].y) / 2.0;
    double cz = (host.mol.atoms[1].z + host.mol.atoms[2].z) / 2.0;
    REQUIRE_THAT(cx, WithinAbs(0.0, 1e-12));
    REQUIRE_THAT(cy, WithinAbs(-1.0, 1e-12));
    REQUIRE_THAT(cz, WithinAbs(0.0, 1e-12));
    REQUIRE_FALSE(host.add_pending);
    REQUIRE(host.sel == std::vector<int>{1, 2});

    // Updating the rotation centre must not make the existing molecule jump onscreen.
    REQUIRE_THAT(host.view.pan_x, WithinAbs(20.0 + 200.0 / 3.0, 1e-10));
    REQUIRE_THAT(host.view.pan_y, WithinAbs(-10.0, 1e-10));
}
