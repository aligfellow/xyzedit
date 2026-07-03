#pragma once

#include <cstdint>
#include <string>

namespace xyzedit {

// Maximum atomic number supported
constexpr int MAX_ELEMENT = 119;

// Get element symbol from atomic number (1-indexed, 0 = "X" dummy)
const std::string& element_symbol(int Z);

// Get atomic number from symbol (case-insensitive first char, sensitive second)
int element_number(const std::string& symbol);

// VDW radius in Angstroms (Charry & Tkatchenko 2024)
double vdw_radius(int Z);

// Is this element a metal?
bool is_metal(int Z);

// Bond detection threshold: bond if d < bond_threshold(Zi, Zj).
// Uses element-pair-specific multipliers on VDW sum (from xyzgraph).
double bond_threshold(int Zi, int Zj);

// CPK color as 0xRRGGBB (a user override from ~/.config/xyzedit/elements wins).
uint32_t cpk_color(int Z);

// Load per-element colour overrides from ~/.config/xyzedit/elements (lines
// "SYM = RRGGBB"); listed elements override cpk_color, others keep the CPK table.
void load_element_overrides();

// True if the user set an explicit colour for this element (theming leaves it alone).
bool element_overridden(int Z);

// Standard valence (number of bonds) for common organic elements.
// Returns 0 for elements without a standard organic valence.
int standard_valence(int Z);

}  // namespace xyzedit
