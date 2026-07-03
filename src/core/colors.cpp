#include "core/colors.h"

#include "core/settings.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace xyzedit {
namespace colors {

// Live theme values (set by apply()). Atom colours are CPK (see elements.cpp).
uint32_t BG_VIEWPORT    = 0x1e1e1e;
uint32_t BG_PANEL       = 0x252526;
uint32_t BG_TOOLBAR     = 0x333333;
uint32_t BG_STATUSBAR   = 0x1e1e1e;
uint32_t BG_CMDBAR      = 0x2d2d30;
uint32_t TEXT_PRIMARY   = 0xd4d4d4;
uint32_t TEXT_DIM       = 0x858585;
uint32_t SELECTION_COLOR = 0xFFD700;
uint32_t HOT_ATOM_COLOR  = 0xFF4444;
uint32_t TARGET_COLOR    = 0x44FF44;
uint32_t BOND_COLOR      = 0xC0C0C0;

namespace {

double g_theme_sat = 0.5;  // mean saturation of the active theme's accents (base08..0F)

void rgb_to_hsv(uint32_t rgb, double& h, double& s, double& v) {
    double r = ((rgb >> 16) & 0xFF) / 255.0, g = ((rgb >> 8) & 0xFF) / 255.0, b = (rgb & 0xFF) / 255.0;
    double mx = std::max({r, g, b}), mn = std::min({r, g, b}), d = mx - mn;
    v = mx;
    s = (mx <= 0.0) ? 0.0 : d / mx;
    if (d <= 0.0) { h = 0.0; return; }
    if (mx == r)      h = 60.0 * std::fmod((g - b) / d, 6.0);
    else if (mx == g) h = 60.0 * ((b - r) / d + 2.0);
    else              h = 60.0 * ((r - g) / d + 4.0);
    if (h < 0.0) h += 360.0;
}

uint32_t hsv_to_rgb(double h, double s, double v) {
    double c = v * s, x = c * (1.0 - std::fabs(std::fmod(h / 60.0, 2.0) - 1.0)), m = v - c;
    double r, g, b;
    if (h < 60)       { r = c; g = x; b = 0; }
    else if (h < 120) { r = x; g = c; b = 0; }
    else if (h < 180) { r = 0; g = c; b = x; }
    else if (h < 240) { r = 0; g = x; b = c; }
    else if (h < 300) { r = x; g = 0; b = c; }
    else              { r = c; g = 0; b = x; }
    auto ch = [&](double t) {
        return static_cast<uint32_t>(std::clamp((t + m) * 255.0 + 0.5, 0.0, 255.0));
    };
    return (ch(r) << 16) | (ch(g) << 8) | ch(b);
}

// A base16 palette. base[0..7] run darkest-background to lightest-foreground;
// base[8..15] are accents: red, orange, yellow, green, cyan, blue, magenta, brown.
// Every UI role below is expressed as a level, so any base16 palette re-themes the
// whole app.
struct Base16 { uint32_t base[16]; };

struct NamedTheme { std::string name; Base16 palette; };

void apply_base16(const Base16& p) {
    BG_VIEWPORT     = p.base[0x0];  // editor / main viewport
    BG_PANEL        = p.base[0x1];  // sidebar
    BG_TOOLBAR      = p.base[0x2];  // controls / tab bar
    BG_STATUSBAR    = p.base[0x0];
    BG_CMDBAR       = p.base[0x2];  // command strip: toolbar level, distinct from the sidebar
    TEXT_PRIMARY    = p.base[0x5];  // default foreground
    TEXT_DIM        = p.base[0x3];  // comments / secondary (on the viewport bg)
    BOND_COLOR      = p.base[0x4];
    int hl = std::clamp(settings().highlight_slot, 8, 14);
    SELECTION_COLOR = p.base[hl];  // user-chosen accent (selection)
    // Removal ring: red, or magenta when red is already the selection accent.
    HOT_ATOM_COLOR  = p.base[hl == 8 ? 0xE : 0x8];
    TARGET_COLOR    = p.base[0xB];  // green accent (merge target)

    double ssum = 0.0;  // mean accent saturation, for themed atom colours
    for (int i = 8; i < 16; ++i) { double hh, ss, vv; rgb_to_hsv(p.base[i], hh, ss, vv); ssum += ss; }
    g_theme_sat = ssum / 8.0;
}

// Built-in base16 schemes (order = display order). base00..base0F.
const std::vector<NamedTheme>& builtins() {
    static const std::vector<NamedTheme> t = {
        {"dark", {{
            0x1e1e1e, 0x252526, 0x333333, 0x858585, 0xb0b0b0, 0xd4d4d4, 0xe8e8e8, 0xffffff,
            0xf44747, 0xce9178, 0xffd700, 0x4ec9b0, 0x56b6c2, 0x569cd6, 0xc586c0, 0xd7ba7d,
        }}},
        {"light", {{
            0xffffff, 0xf3f3f3, 0xe0e0e0, 0xa0a0a0, 0x6e6e6e, 0x333333, 0x202020, 0x000000,
            0xc0392b, 0xd35400, 0xb58900, 0x2e7d32, 0x00838f, 0x1565c0, 0x6a1b9a, 0x8d6e63,
        }}},
        {"nord", {{
            0x2e3440, 0x3b4252, 0x434c5e, 0x4c566a, 0xd8dee9, 0xe5e9f0, 0xeceff4, 0x8fbcbb,
            0xbf616a, 0xd08770, 0xebcb8b, 0xa3be8c, 0x88c0d0, 0x81a1c1, 0xb48ead, 0x5e81ac,
        }}},
        {"catppuccin-mocha", {{
            0x1e1e2e, 0x181825, 0x313244, 0x45475a, 0x585b70, 0xcdd6f4, 0xf5e0dc, 0xb4befe,
            0xf38ba8, 0xfab387, 0xf9e2af, 0xa6e3a1, 0x94e2d5, 0x89b4fa, 0xcba6f7, 0xf2cdcd,
        }}},
        {"catppuccin-latte", {{
            0xeff1f5, 0xe6e9ef, 0xccd0da, 0xbcc0cc, 0xacb0be, 0x4c4f69, 0xdc8a78, 0x7287fd,
            0xd20f39, 0xfe640b, 0xdf8e1d, 0x40a02b, 0x179299, 0x1e66f5, 0x8839ef, 0xdd7878,
        }}},
        {"gruvbox-dark", {{
            0x282828, 0x3c3836, 0x504945, 0x665c54, 0xbdae93, 0xd5c4a1, 0xebdbb2, 0xfbf1c7,
            0xfb4934, 0xfe8019, 0xfabd2f, 0xb8bb26, 0x8ec07c, 0x83a598, 0xd3869b, 0xd65d0e,
        }}},
        {"gruvbox-light", {{
            0xfbf1c7, 0xebdbb2, 0xd5c4a1, 0xbdae93, 0x665c54, 0x504945, 0x3c3836, 0x282828,
            0x9d0006, 0xaf3a03, 0xb57614, 0x79740e, 0x427b58, 0x076678, 0x8f3f71, 0xd65d0e,
        }}},
        {"onedark", {{
            0x282c34, 0x353b45, 0x3e4451, 0x545862, 0x565c64, 0xabb2bf, 0xb6bdca, 0xc8ccd4,
            0xe06c75, 0xd19a66, 0xe5c07b, 0x98c379, 0x56b6c2, 0x61afef, 0xc678dd, 0xbe5046,
        }}},
        {"dracula", {{
            0x282a36, 0x363447, 0x44475a, 0x6272a4, 0x62d6e8, 0xf8f8f2, 0xf8f8f2, 0xffffff,
            0xff5555, 0xffb86c, 0xf1fa8c, 0x50fa7b, 0x8be9fd, 0xbd93f9, 0xff79c6, 0xd65d0e,
        }}},
        {"solarized-dark", {{
            0x002b36, 0x073642, 0x586e75, 0x657b83, 0x839496, 0x93a1a1, 0xeee8d5, 0xfdf6e3,
            0xdc322f, 0xcb4b16, 0xb58900, 0x859900, 0x2aa198, 0x268bd2, 0x6c71c4, 0xd33682,
        }}},
        {"solarized-light", {{
            0xfdf6e3, 0xeee8d5, 0x93a1a1, 0x839496, 0x657b83, 0x586e75, 0x073642, 0x002b36,
            0xdc322f, 0xcb4b16, 0xb58900, 0x859900, 0x2aa198, 0x268bd2, 0x6c71c4, 0xd33682,
        }}},
    };
    return t;
}

std::vector<NamedTheme> g_custom;  // loaded from ~/.config/xyzedit/themes/*.theme

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

// "base0A" / "0A" / "10" (hex) -> 0..15, else -1.
int parse_index(std::string k) {
    for (char& c : k) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (k.rfind("base", 0) == 0) k = k.substr(4);
    if (k.empty()) return -1;
    try {
        size_t used = 0;
        int v = std::stoi(k, &used, 16);
        return (used == k.size() && v >= 0 && v < 16) ? v : -1;
    } catch (...) { return -1; }
}

bool parse_hex(std::string v, uint32_t& out) {
    v = trim(v);
    if (!v.empty() && v[0] == '#') v = v.substr(1);
    if (v.rfind("0x", 0) == 0 || v.rfind("0X", 0) == 0) v = v.substr(2);
    if (v.empty()) return false;
    try { out = static_cast<uint32_t>(std::stoul(v, nullptr, 16)) & 0xFFFFFF; return true; }
    catch (...) { return false; }
}

// Parse a *.theme file (16 lines base00..base0F). All 16 required for validity.
bool parse_theme_file(const fs::path& path, Base16& out) {
    std::ifstream f(path);
    if (!f) return false;
    bool got[16] = {false};
    std::string line;
    while (std::getline(f, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        int idx = parse_index(trim(line.substr(0, eq)));
        uint32_t col;
        if (idx >= 0 && parse_hex(line.substr(eq + 1), col)) {
            out.base[idx] = col;
            got[idx] = true;
        }
    }
    for (bool g : got) if (!g) return false;
    return true;
}

const Base16* find_palette(const std::string& name) {
    for (const auto& t : g_custom) if (t.name == name) return &t.palette;
    for (const auto& t : builtins()) if (t.name == name) return &t.palette;
    return nullptr;
}

}  // namespace

void load_custom_themes() {
    g_custom.clear();
    std::error_code ec;
    fs::path dir = fs::path(config_dir()) / "themes";
    if (!fs::is_directory(dir, ec)) return;
    std::vector<NamedTheme> found;
    for (const auto& e : fs::directory_iterator(dir, ec)) {
        if (e.path().extension() != ".theme") continue;
        Base16 p;
        if (parse_theme_file(e.path(), p)) found.push_back({e.path().stem().string(), p});
    }
    std::sort(found.begin(), found.end(),
              [](const NamedTheme& a, const NamedTheme& b) { return a.name < b.name; });
    g_custom = std::move(found);
}

std::vector<std::string> list_themes() {
    std::vector<std::string> out;
    for (const auto& t : builtins()) out.push_back(t.name);
    for (const auto& t : g_custom) out.push_back(t.name);
    return out;
}

long long appearance_mtime() {
    long long m = 0;
    std::error_code ec;
    fs::path base(config_dir());
    auto stamp = [&](const fs::path& p) {
        auto t = fs::last_write_time(p, ec);
        if (!ec) m = std::max(m, static_cast<long long>(t.time_since_epoch().count()));
    };
    fs::path themes = base / "themes";
    if (fs::is_directory(themes, ec)) {
        stamp(themes);  // catches added/removed files
        for (const auto& e : fs::directory_iterator(themes, ec))
            if (e.path().extension() == ".theme") stamp(e.path());
    }
    stamp(base / "elements");
    return m;
}

void apply(const std::string& name) {
    const Base16* p = find_palette(name);
    if (!p) p = find_palette("dark");
    if (p) apply_base16(*p);
}

uint32_t themed_atom(uint32_t rgb, double amount) {
    double h, s, v;
    rgb_to_hsv(rgb, h, s, v);
    // Only *mute* toward the theme, never add saturation: boosting saturation would
    // amplify the faint fog/shading tints on near-greys (C, H) and make them jump hue.
    if (s <= g_theme_sat) return rgb;
    double s2 = s + amount * (g_theme_sat - s);  // s2 < s, continuous at the boundary
    return hsv_to_rgb(h, s2, v);
}

}  // namespace colors
}  // namespace xyzedit
