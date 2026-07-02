#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <filesystem>

#include "core/settings.h"

using namespace xyzedit;
namespace fs = std::filesystem;

TEST_CASE("settings - config path + save/load roundtrip") {
    fs::path tmp = fs::temp_directory_path() / "xyzedit_cfg_test";
    fs::remove_all(tmp);
    setenv("XDG_CONFIG_HOME", tmp.string().c_str(), 1);

    // The config path honours XDG_CONFIG_HOME.
    REQUIRE(config_file_path().find(tmp.string()) != std::string::npos);

    settings().atom_scale = 1.7;
    settings().bond_width = 3.5;
    settings().theme = "light";
    save_settings();
    REQUIRE(fs::exists(config_file_path()));

    settings() = RenderSettings{};  // reset to defaults
    REQUIRE(settings().atom_scale != 1.7);  // reset cleared the saved value

    load_settings();
    REQUIRE(settings().atom_scale == 1.7);
    REQUIRE(settings().bond_width == 3.5);
    REQUIRE(settings().theme == "light");

    fs::remove_all(tmp);
    unsetenv("XDG_CONFIG_HOME");
    settings() = RenderSettings{};  // don't leak into other tests
}
