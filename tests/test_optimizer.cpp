#include <catch2/catch_test_macros.hpp>

#include <algorithm>

#include "core/app_host.h"
#include "core/optimizer.h"
#include "core/view_state.h"

using namespace xyzedit;

namespace {
struct OptHost : public AppHost {
    ViewState view;
    int calls = 0;
    int charge = 99;
    int multiplicity = 99;
    std::string warning;

    void set_status(const std::string&) override {}
    void set_warning(const std::string& s) override { warning = s; }
    void update_title() override {}
    void set_selection(const std::vector<int>&) override {}
    std::vector<int> get_selection() override { return {}; }
    void clear_selection() override {}
    void quit() override {}
    void start_optimization(bool, XtbMethod, int c, int m, const std::string&, int) override {
        ++calls;
        charge = c;
        multiplicity = m;
    }
    ViewState& get_view() override { return view; }
    void do_redraw() override {}
};
}  // namespace

TEST_CASE("xtb_method_name maps every method") {
    CHECK(std::string(xtb_method_name(XtbMethod::GFNFF)) == "GFN-FF");
    CHECK(std::string(xtb_method_name(XtbMethod::GFN2)) == "GFN2-xTB");
    CHECK(std::string(xtb_method_name(XtbMethod::GXTB)) == "g-xTB");
}

TEST_CASE("expand_scope one shell includes neighbors") {
    Molecule mol;
    // 0-1-2-3 chain
    mol.add_atom(6, 0, 0, 0);
    mol.add_atom(6, 1, 0, 0);
    mol.add_atom(6, 2, 0, 0);
    mol.add_atom(6, 3, 0, 0);
    mol.add_bond(0, 1);
    mol.add_bond(1, 2);
    mol.add_bond(2, 3);

    auto scope = expand_scope(mol, {1}, 1);
    REQUIRE(scope.size() == 3);
    REQUIRE(std::find(scope.begin(), scope.end(), 0) != scope.end());
    REQUIRE(std::find(scope.begin(), scope.end(), 1) != scope.end());
    REQUIRE(std::find(scope.begin(), scope.end(), 2) != scope.end());
}

TEST_CASE("expand_scope two shells reaches farther atoms") {
    Molecule mol;
    // 0-1-2-3 chain
    mol.add_atom(6, 0, 0, 0);
    mol.add_atom(6, 1, 0, 0);
    mol.add_atom(6, 2, 0, 0);
    mol.add_atom(6, 3, 0, 0);
    mol.add_bond(0, 1);
    mol.add_bond(1, 2);
    mol.add_bond(2, 3);

    auto scope = expand_scope(mol, {1}, 2);
    REQUIRE(scope.size() == 4);
    REQUIRE(std::find(scope.begin(), scope.end(), 3) != scope.end());
}

TEST_CASE("infer multiplicity from electron parity") {
    Molecule mol;
    mol.add_atom(7, 0, 0, 0);
    mol.add_atom(8, 1, 0, 0);

    CHECK(infer_multiplicity(mol, 0) == 2);  // 15 electrons
    CHECK(infer_multiplicity(mol, 1) == 1);  // 14 electrons
    CHECK(infer_multiplicity(mol, -1) == 1); // 16 electrons
}

TEST_CASE(":o infers multiplicity after applying charge") {
    OptHost host;
    host.mol.add_atom(7, 0, 0, 0);
    host.mol.add_atom(8, 1, 0, 0);

    host.execute_command(":o all");
    CHECK(host.calls == 1);
    CHECK(host.charge == 0);
    CHECK(host.multiplicity == 2);

    host.execute_command(":o all c=1");
    CHECK(host.calls == 2);
    CHECK(host.charge == 1);
    CHECK(host.multiplicity == 1);

    host.execute_command(":o all c=1 m=3");
    CHECK(host.calls == 3);
    CHECK(host.multiplicity == 3);
}

TEST_CASE(":o rejects invalid charge and multiplicity") {
    OptHost host;
    host.mol.add_atom(6, 0, 0, 0);

    host.execute_command(":o c=1x");
    CHECK(host.calls == 0);
    CHECK_FALSE(host.warning.empty());

    host.warning.clear();
    host.execute_command(":o m=0");
    CHECK(host.calls == 0);
    CHECK_FALSE(host.warning.empty());
}
