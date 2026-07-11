#include "core/settings.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace xyzedit {

RenderSettings& settings() {
    static RenderSettings s;
    return s;
}

std::string config_dir() {
#if defined(_WIN32)
    const char* appdata = std::getenv("APPDATA");
    std::string base = (appdata && appdata[0]) ? appdata : ".";
    return base + "\\xyzedit";
#else
    // Linux and macOS: honour XDG_CONFIG_HOME, else ~/.config (consistent everywhere).
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    if (xdg && xdg[0]) return std::string(xdg) + "/xyzedit";
    const char* home = std::getenv("HOME");
    std::string h = (home && home[0]) ? home : ".";
    return h + "/.config/xyzedit";
#endif
}

std::string config_file_path() {
    return (fs::path(config_dir()) / "config").string();
}

static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

void load_settings() {
    std::ifstream f(config_file_path());
    if (!f) return;
    RenderSettings& s = settings();
    std::string line;
    while (std::getline(f, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = trim(line.substr(0, eq));
        std::string val = trim(line.substr(eq + 1));
        try {
            if (key == "atom_scale")            s.atom_scale = std::stod(val);
            else if (key == "bond_width")       s.bond_width = std::stod(val);
            else if (key == "outline_width")    s.outline_width = std::stod(val);
            else if (key == "fog_strength")     s.fog_strength = std::stod(val);
            else if (key == "gradient_strength") s.gradient_strength = std::stod(val);
            else if (key == "atom_shading")     s.atom_shading = std::clamp(std::stoi(val), 0, 4);
            else if (key == "bond_color")       s.bond_color = std::stoul(val, nullptr, 0);
            else if (key == "outline_color")    s.outline_color = std::stoul(val, nullptr, 0);
            else if (key == "highlight_slot")   s.highlight_slot = std::clamp(std::stoi(val), 8, 14);
            else if (key == "atom_theme")       s.atom_theme = std::clamp(std::stod(val), 0.0, 1.0);
            else if (key == "theme")            s.theme = val;
            else if (key == "opt_threads")      s.opt_threads = std::max(1, std::stoi(val));
            else if (key == "remote_render")    s.remote_render = std::stoi(val) != 0;
        } catch (...) { /* ignore malformed values */ }
    }
}

void save_settings() {
    std::error_code ec;
    fs::create_directories(config_dir(), ec);
    std::ofstream f(config_file_path());
    if (!f) return;
    const RenderSettings& s = settings();
    f << "# xyzedit config\n"
      << "theme = " << s.theme << "\n"
      << "atom_scale = " << s.atom_scale << "\n"
      << "bond_width = " << s.bond_width << "\n"
      << "outline_width = " << s.outline_width << "\n"
      << "fog_strength = " << s.fog_strength << "\n"
      << "gradient_strength = " << s.gradient_strength << "\n"
      << "atom_shading = " << s.atom_shading << "  # 0 flat 1 simple 2 simple-fast 3 full-fast 4 full\n"
      << "bond_color = " << s.bond_color << "  # 0 = default grey, else decimal 0xRRGGBB\n"
      << "outline_color = " << s.outline_color << "  # atom outline disc, decimal 0xRRGGBB\n"
      << "highlight_slot = " << s.highlight_slot << "  # base16 accent slot for selection (8-14)\n"
      << "atom_theme = " << s.atom_theme << "  # CPK grade toward theme, 0 = CPK .. 1 = full\n"
      << "opt_threads = " << s.opt_threads << "  # xTB OpenMP thread count\n"
      << "remote_render = " << (s.remote_render ? 1 : 0)
      << "  # raw-X11 viewport for SSH X-forwarding (no antialiasing)\n";
}

}  // namespace xyzedit
