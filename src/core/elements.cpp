#include "core/elements.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <unordered_map>

namespace xyzedit {

// Element symbols indexed by atomic number (0 = dummy)
static const std::string SYMBOLS[] = {
    "X",  "H",  "He", "Li", "Be", "B",  "C",  "N",  "O",  "F",   // 0-9
    "Ne", "Na", "Mg", "Al", "Si", "P",  "S",  "Cl", "Ar", "K",   // 10-19
    "Ca", "Sc", "Ti", "V",  "Cr", "Mn", "Fe", "Co", "Ni", "Cu",  // 20-29
    "Zn", "Ga", "Ge", "As", "Se", "Br", "Kr", "Rb", "Sr", "Y",   // 30-39
    "Zr", "Nb", "Mo", "Tc", "Ru", "Rh", "Pd", "Ag", "Cd", "In",  // 40-49
    "Sn", "Sb", "Te", "I",  "Xe", "Cs", "Ba", "La", "Ce", "Pr",  // 50-59
    "Nd", "Pm", "Sm", "Eu", "Gd", "Tb", "Dy", "Ho", "Er", "Tm",  // 60-69
    "Yb", "Lu", "Hf", "Ta", "W",  "Re", "Os", "Ir", "Pt", "Au",  // 70-79
    "Hg", "Tl", "Pb", "Bi", "Po", "At", "Rn", "Fr", "Ra", "Ac",  // 80-89
    "Th", "Pa", "U",  "Np", "Pu", "Am", "Cm", "Bk", "Cf", "Es",  // 90-99
    "Fm", "Md", "No", "Lr", "Rf", "Db", "Sg", "Bh", "Hs", "Mt",  // 100-109
    "Ds", "Rg", "Cn", "Nh", "Fl", "Mc", "Lv", "Ts", "Og",        // 110-118
};

// VDW radii in Angstroms, converted from bohr (* 0.529177).
// Source: Charry & Tkatchenko, JCTC 2024, 20, 7469-7478.
static constexpr double VDW[] = {
    1.0000,  // 0   X  (dummy)
    1.6747,  // 1   H
    1.4145,  // 2   He
    2.7991,  // 3   Li
    2.2688,  // 4   Be
    2.0798,  // 5   B
    1.9101,  // 6   C
    1.7981,  // 7   N
    1.7145,  // 8   O
    1.6310,  // 9   F
    1.5535,  // 10  Ne
    2.7967,  // 11  Na
    2.4846,  // 12  Mg
    2.4117,  // 13  Al
    2.2654,  // 14  Si
    2.1395,  // 15  P
    2.0634,  // 16  S
    1.9813,  // 17  Cl
    1.9052,  // 18  Ar
    3.0366,  // 19  K
    2.7919,  // 20  Ca
    2.5967,  // 21  Sc
    2.6083,  // 22  Ti
    2.5570,  // 23  V
    2.5395,  // 24  Cr
    2.4681,  // 25  Mn
    2.4358,  // 26  Fe
    2.3945,  // 27  Co
    2.3554,  // 28  Ni
    2.3416,  // 29  Cu
    2.2774,  // 30  Zn
    2.3622,  // 31  Ga
    2.2882,  // 32  Ge
    2.1961,  // 33  As
    2.1855,  // 34  Se
    2.0871,  // 35  Br
    2.0214,  // 36  Kr
    3.0796,  // 37  Rb
    2.8734,  // 38  Sr
    2.7941,  // 39  Y
    2.6506,  // 40  Zr
    2.6004,  // 41  Nb
    2.5570,  // 42  Mo
    2.5215,  // 43  Tc
    2.4887,  // 44  Ru
    2.4554,  // 45  Rh
    2.1527,  // 46  Pd
    2.3945,  // 47  Ag
    2.3342,  // 48  Cd
    2.4527,  // 49  In
    2.3818,  // 50  Sn
    2.3120,  // 51  Sb
    2.2712,  // 52  Te
    2.2251,  // 53  I
    2.1666,  // 54  Xe
    3.1805,  // 55  Cs
    3.0089,  // 56  Ba
    2.9094,  // 57  La
    2.8898,  // 58  Ce
    2.9115,  // 59  Pr
    2.8957,  // 60  Nd
    2.8798,  // 61  Pm
    2.8628,  // 62  Sm
    2.8454,  // 63  Eu
    2.7845,  // 64  Gd
    2.8136,  // 65  Tb
    2.8015,  // 66  Dy
    2.7792,  // 67  Ho
    2.7639,  // 68  Er
    2.7475,  // 69  Tm
    2.7337,  // 70  Yb
    2.7279,  // 71  Lu
    2.6194,  // 72  Hf
    2.4977,  // 73  Ta
    2.4660,  // 74  W
    2.4358,  // 75  Re
    2.4067,  // 76  Os
    2.3882,  // 77  Ir
    2.3485,  // 78  Pt
    2.2538,  // 79  Au
    2.2347,  // 80  Hg
    2.3622,  // 81  Tl
    2.3416,  // 82  Pb
    2.3485,  // 83  Bi
    2.3194,  // 84  Po
    2.3040,  // 85  At
    2.2448,  // 86  Rn
    3.0768,  // 87  Fr
    2.9660,  // 88  Ra
    2.8856,  // 89  Ac
    2.9158,  // 90  Th
    2.7739,  // 91  Pa
    2.7046,  // 92  U
    2.7665,  // 93  Np
    2.7147,  // 94  Pu
    2.7094,  // 95  Am
    2.7464,  // 96  Cm
    2.6935,  // 97  Bk
    2.6829,  // 98  Cf
    2.6723,  // 99  Es
    2.6565,  // 100 Fm
    2.6406,  // 101 Md
    2.6438,  // 102 No
    3.0798,  // 103 Lr
    2.6506,  // 104 Rf
    2.3040,  // 105 Db
    2.2882,  // 106 Sg
    2.2712,  // 107 Bh
    2.2538,  // 108 Hs
    2.2358,  // 109 Mt
    2.2162,  // 110 Ds
    2.2173,  // 111 Rg
    2.1744,  // 112 Cn
    2.1855,  // 113 Nh
    2.2061,  // 114 Fl
    2.4818,  // 115 Mc
    2.4818,  // 116 Lv  (estimated)
    2.5083,  // 117 Ts
    2.4130,  // 118 Og
};

// CPK colors as 0xRRGGBB.
// Source: xyzrender/src/xyzrender/colors.py (_CPK array)
static constexpr uint32_t CPK[] = {
    0x999999,  // 0   X  (dummy)
    0xF0F0F0,  // 1   H   (off-white; CPK 0xFFFFFF)
    0xD9FFFF,  // 2   He
    0xCC80FF,  // 3   Li
    0xC2FF00,  // 4   Be
    0xFFB5B5,  // 5   B
    0x909090,  // 6   C
    0x3050F8,  // 7   N
    0xFF0D0D,  // 8   O
    0x90E050,  // 9   F
    0xB3E3F5,  // 10  Ne
    0xAB5CF2,  // 11  Na
    0x8AFF00,  // 12  Mg
    0xBFA6A6,  // 13  Al
    0xF0C8A0,  // 14  Si
    0xFF8000,  // 15  P
    0xFFFF30,  // 16  S
    0x1FF01F,  // 17  Cl
    0x80D1E3,  // 18  Ar
    0x8F40D4,  // 19  K
    0x3DFF00,  // 20  Ca
    0xE6E6E6,  // 21  Sc
    0xBFC2C7,  // 22  Ti
    0xA6A6AB,  // 23  V
    0x8A99C7,  // 24  Cr
    0x9C7AC7,  // 25  Mn
    0xE06633,  // 26  Fe
    0xF090A0,  // 27  Co
    0x50D050,  // 28  Ni
    0xC88033,  // 29  Cu
    0x7D80B0,  // 30  Zn
    0xC28F8F,  // 31  Ga
    0x668F8F,  // 32  Ge
    0xBD80E3,  // 33  As
    0xFFA100,  // 34  Se
    0xA62929,  // 35  Br
    0x5CB8D1,  // 36  Kr
    0x702EB0,  // 37  Rb
    0x00FF00,  // 38  Sr
    0x94FFFF,  // 39  Y
    0x94E0E0,  // 40  Zr
    0x73C2C9,  // 41  Nb
    0x54B5B5,  // 42  Mo
    0x3B9E9E,  // 43  Tc
    0x248F8F,  // 44  Ru
    0x0A7D8C,  // 45  Rh
    0x006985,  // 46  Pd
    0xC0C0C0,  // 47  Ag
    0xFFD98F,  // 48  Cd
    0xA67573,  // 49  In
    0x668080,  // 50  Sn
    0x9E63B5,  // 51  Sb
    0xD47A00,  // 52  Te
    0x940094,  // 53  I
    0x429EB0,  // 54  Xe
    0x57178F,  // 55  Cs
    0x00C900,  // 56  Ba
    0x70D4FF,  // 57  La
    0xFFFFC7,  // 58  Ce
    0xD9FFC7,  // 59  Pr
    0xC7FFC7,  // 60  Nd
    0xA3FFC7,  // 61  Pm
    0x8FFFC7,  // 62  Sm
    0x61FFC7,  // 63  Eu
    0x45FFC7,  // 64  Gd
    0x30FFC7,  // 65  Tb
    0x1FFFC7,  // 66  Dy
    0x00FF9C,  // 67  Ho
    0x00E675,  // 68  Er
    0x00D452,  // 69  Tm
    0x00BF38,  // 70  Yb
    0x00AB24,  // 71  Lu
    0x4DC2FF,  // 72  Hf
    0x4DA6FF,  // 73  Ta
    0x2194D6,  // 74  W
    0x267DAB,  // 75  Re
    0x266696,  // 76  Os
    0x175487,  // 77  Ir
    0xD0D0E0,  // 78  Pt
    0xFFD123,  // 79  Au
    0xB8B8D0,  // 80  Hg
    0xA6544D,  // 81  Tl
    0x575961,  // 82  Pb
    0x9E4FB5,  // 83  Bi
    0xAB5C00,  // 84  Po
    0x754F45,  // 85  At
    0x428296,  // 86  Rn
    0x420066,  // 87  Fr
    0x007D00,  // 88  Ra
    0x70ABFA,  // 89  Ac
    0x00BAFF,  // 90  Th
    0x00A1FF,  // 91  Pa
    0x008FFF,  // 92  U
    0x0080FF,  // 93  Np
    0x006BFF,  // 94  Pu
    0x545CF2,  // 95  Am
    0x785CE3,  // 96  Cm
    0x8A4FE3,  // 97  Bk
    0xA136D4,  // 98  Cf
    0xB31FD4,  // 99  Es
    0xB31FBA,  // 100 Fm
    0xB30DA6,  // 101 Md
    0xBD0D87,  // 102 No
    0xC70066,  // 103 Lr
    0xCC0059,  // 104 Rf
    0xA0A0A0,  // 105 Db
    0xA0A0A0,  // 106 Sg
    0xA0A0A0,  // 107 Bh
    0xA0A0A0,  // 108 Hs
    0xA0A0A0,  // 109 Mt
    0xA0A0A0,  // 110 Ds
    0xA0A0A0,  // 111 Rg
    0xA0A0A0,  // 112 Cn
    0xA0A0A0,  // 113 Nh
    0xA0A0A0,  // 114 Fl
    0xA0A0A0,  // 115 Mc
    0xA0A0A0,  // 116 Lv
    0xA0A0A0,  // 117 Ts
    0xA0A0A0,  // 118 Og
};

const std::string& element_symbol(int Z) {
    static const std::string dummy = "X";
    if (Z < 0 || Z >= MAX_ELEMENT) return dummy;
    return SYMBOLS[Z];
}

int element_number(const std::string& sym) {
    // Build lookup table on first call
    static std::unordered_map<std::string, int> lookup = [] {
        std::unordered_map<std::string, int> m;
        for (int i = 0; i < MAX_ELEMENT; ++i) {
            m[SYMBOLS[i]] = i;
        }
        return m;
    }();

    auto it = lookup.find(sym);
    if (it != lookup.end()) return it->second;

    // Try capitalizing first letter only: "ca" -> "Ca"
    if (sym.size() >= 1) {
        std::string normalized;
        normalized += static_cast<char>(std::toupper(sym[0]));
        for (size_t i = 1; i < sym.size(); ++i)
            normalized += static_cast<char>(std::tolower(sym[i]));
        it = lookup.find(normalized);
        if (it != lookup.end()) return it->second;
    }

    return 0;  // unknown -> dummy
}

double vdw_radius(int Z) {
    if (Z < 0 || Z >= MAX_ELEMENT) return 1.91;  // default to carbon
    return VDW[Z];
}

// Bond threshold multiplier for VDW sum, following xyzgraph's approach.
// Simplified: element-pair-specific factors applied to (vdw_i + vdw_j).
// Source: xyzgraph/src/xyzgraph/parameters.py BondThresholds
bool is_metal(int Z) {
    // Alkali, alkaline earth, transition metals, lanthanides, actinides
    if (Z >= 3 && Z <= 4) return true;    // Li, Be
    if (Z >= 11 && Z <= 13) return true;  // Na, Mg, Al
    if (Z >= 19 && Z <= 32) return true;  // K-Ge (transition metals + Ga, Ge)
    if (Z >= 37 && Z <= 51) return true;  // Rb-Sb
    if (Z >= 55 && Z <= 84) return true;  // Cs-Po
    if (Z >= 87) return true;             // Fr+
    return false;
}

double bond_threshold(int Zi, int Zj) {
    double vdw_sum = VDW[std::clamp(Zi, 0, MAX_ELEMENT - 1)] +
                     VDW[std::clamp(Zj, 0, MAX_ELEMENT - 1)];
    bool hi = (Zi == 1), hj = (Zj == 1);
    bool mi = is_metal(Zi), mj = is_metal(Zj);

    double factor;
    if (hi && hj) {
        factor = 0.38;  // H-H: tight
    } else if (hi || hj) {
        factor = (mi || mj) ? 0.45 : 0.42;  // H-nonmetal or H-metal
    } else if (mi && mj) {
        factor = 0.70;  // metal-metal
    } else if (mi || mj) {
        factor = 0.65;  // metal-ligand
    } else {
        factor = 0.55;  // nonmetal-nonmetal
    }
    return factor * vdw_sum;
}
// User per-element colour overrides (Z -> 0xRRGGBB), loaded from config.
static std::unordered_map<int, uint32_t> g_color_overrides;

uint32_t cpk_color(int Z) {
    auto it = g_color_overrides.find(Z);
    if (it != g_color_overrides.end()) return it->second;
    if (Z < 0 || Z >= MAX_ELEMENT) return 0x999999;
    return CPK[Z];
}

void load_element_overrides() {
    g_color_overrides.clear();
#if defined(_WIN32)
    const char* appdata = std::getenv("APPDATA");
    std::string dir = (appdata && appdata[0]) ? std::string(appdata) + "\\xyzedit" : ".\\xyzedit";
    std::string path = dir + "\\elements";
#else
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    const char* home = std::getenv("HOME");
    std::string dir = (xdg && xdg[0])   ? std::string(xdg) + "/xyzedit"
                    : (home && home[0]) ? std::string(home) + "/.config/xyzedit"
                                        : "./.config/xyzedit";
    std::string path = dir + "/elements";
#endif
    std::ifstream f(path);
    if (!f) return;
    std::string line;
    while (std::getline(f, line)) {
        size_t a = line.find_first_not_of(" \t\r\n");
        if (a == std::string::npos || line[a] == '#' || line[a] == ';') continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string sym = line.substr(a, eq - a);
        sym.erase(sym.find_last_not_of(" \t\r\n") + 1);
        std::string val = line.substr(eq + 1);
        size_t va = val.find_first_not_of(" \t\r\n#");
        if (va == std::string::npos) continue;
        if (val.compare(va, 2, "0x") == 0 || val.compare(va, 2, "0X") == 0) va += 2;
        val = val.substr(va);
        int Z = element_number(sym);
        if (Z <= 0) continue;
        try {
            g_color_overrides[Z] = static_cast<uint32_t>(std::stoul(val, nullptr, 16)) & 0xFFFFFF;
        } catch (...) {}
    }
}

int standard_valence(int Z) {
    switch (Z) {
        case 1: return 1;   // H
        case 5: return 3;   // B
        case 6: return 4;   // C
        case 7: return 3;   // N
        case 8: return 2;   // O
        case 9: return 1;   // F
        case 14: return 4;  // Si
        case 15: return 3;  // P
        case 16: return 2;  // S
        case 17: return 1;  // Cl
        case 35: return 1;  // Br
        case 53: return 1;  // I
        default: return 0;
    }
}

}  // namespace xyzedit
