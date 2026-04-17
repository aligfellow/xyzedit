#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>

#include "core/optimizer.h"

using namespace xyzedit;

namespace fs = std::filesystem;

namespace {

struct ScopedEnvVar {
    std::string key;
    bool had_value = false;
    std::string old_value;

    ScopedEnvVar(const char* name, const std::string& value) : key(name) {
        if (const char* cur = std::getenv(name)) {
            had_value = true;
            old_value = cur;
        }
        setenv(key.c_str(), value.c_str(), 1);
    }

    ~ScopedEnvVar() {
        if (had_value) setenv(key.c_str(), old_value.c_str(), 1);
        else unsetenv(key.c_str());
    }
};

Molecule make_test_molecule() {
    Molecule mol;
    mol.add_atom(6, 0.0, 0.0, 0.0);
    mol.add_atom(1, 1.0, 0.0, 0.0);
    mol.add_bond(0, 1);
    return mol;
}

fs::path fake_driver_path() {
    return fs::path(__FILE__).parent_path() / "helpers" / "fake_tblite_driver.py";
}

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

TEST_CASE("optimize_geometry uses tblite driver and forwards options") {
    auto capture = fs::temp_directory_path() / "xyzedit_tblite_capture.txt";
    std::error_code ec;
    fs::remove(capture, ec);

    ScopedEnvVar driver("XYZEDIT_TBLITE_DRIVER", fake_driver_path().string());
    ScopedEnvVar python("XYZEDIT_PYTHON_EXECUTABLE", "python3");
    ScopedEnvVar mode("XYZEDIT_FAKE_TBLITE_MODE", "success");
    ScopedEnvVar capture_env("XYZEDIT_FAKE_TBLITE_CAPTURE", capture.string());

    Molecule mol = make_test_molecule();
    OptimizeOptions opts;
    opts.method = XtbMethod::GFN2;
    opts.charge = 1;
    opts.multiplicity = 2;
    opts.opt_level = "tight";
    opts.optimize_all = false;
    opts.active_atoms = {0};
    opts.live_preview = true;

    int preview_calls = 0;
    int last_iter = -1;
    opts.on_preview = [&](const Molecule& preview, int iter) {
        preview_calls++;
        last_iter = iter;
        REQUIRE(preview.size() == mol.size());
    };

    auto result = optimize_geometry(mol, opts);
    REQUIRE(result.ok);
    REQUIRE(result.msg.find("GFN2-xTB") != std::string::npos);
    REQUIRE(result.mol.atoms[0].x == Catch::Approx(0.25));
    REQUIRE(result.mol.atoms[0].y == Catch::Approx(-0.10));
    REQUIRE(result.mol.atoms[0].z == Catch::Approx(0.05));
    REQUIRE(preview_calls >= 1);
    REQUIRE(last_iter == 2);

    REQUIRE(fs::exists(capture));
    std::ifstream in(capture);
    std::string captured((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    REQUIRE(captured.find("method=gfn2") != std::string::npos);
    REQUIRE(captured.find("charge=1") != std::string::npos);
    REQUIRE(captured.find("multiplicity=2") != std::string::npos);
    REQUIRE(captured.find("level=tight") != std::string::npos);
    REQUIRE(captured.find("fixed=1") != std::string::npos);
}

TEST_CASE("optimize_geometry reports missing tblite dependencies clearly") {
    ScopedEnvVar driver("XYZEDIT_TBLITE_DRIVER", fake_driver_path().string());
    ScopedEnvVar python("XYZEDIT_PYTHON_EXECUTABLE", "python3");
    ScopedEnvVar mode("XYZEDIT_FAKE_TBLITE_MODE", "missing_dependency");

    OptimizeOptions opts;
    opts.optimize_all = true;

    auto result = optimize_geometry(make_test_molecule(), opts);
    REQUIRE_FALSE(result.ok);
    REQUIRE(result.msg.find("dependencies missing") != std::string::npos);
    REQUIRE(result.detail.find("Missing Python dependency") != std::string::npos);
}

TEST_CASE("optimize_geometry surfaces backend failures") {
    ScopedEnvVar driver("XYZEDIT_TBLITE_DRIVER", fake_driver_path().string());
    ScopedEnvVar python("XYZEDIT_PYTHON_EXECUTABLE", "python3");
    ScopedEnvVar mode("XYZEDIT_FAKE_TBLITE_MODE", "failure");

    OptimizeOptions opts;
    opts.optimize_all = true;

    auto result = optimize_geometry(make_test_molecule(), opts);
    REQUIRE_FALSE(result.ok);
    REQUIRE(result.msg.find("tblite optimization failed") != std::string::npos);
    REQUIRE(result.detail.find("Fake tblite driver failed") != std::string::npos);
}
