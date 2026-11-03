#pragma once

#include <atomic>
#include <functional>
#include <string>
#include <vector>

#include "core/molecule.h"

namespace xyzedit {

enum class XtbMethod {
    GFNFF,   // GFN-FF force field (fast, default)
    GFN2,    // GFN2-xTB (slower, more accurate)
    GXTB,    // g-xTB (needs the grimme-lab/g-xtb build of xtb; --gxtb flag)
};

struct OptimizeOptions {
    XtbMethod method = XtbMethod::GFNFF;
    std::string opt_level = "loose"; // crude/sloppy/loose/lax/normal/tight/vtight/extreme
    int charge = 0;
    int multiplicity = 0;           // 0 = infer from electron parity
    bool optimize_all = false;
    int threads = 4;                // xTB OpenMP threads (OMP_NUM_THREADS)
    std::vector<int> active_atoms;  // 0-based indices to optimize
    int neighbor_shells = 1;        // used when expanding active_atoms
    bool live_preview = false;      // stream rough intermediate geometries from xTB log
    int preview_interval_ms = 180;  // polling cadence while optimization is running
    std::function<void(const Molecule&, int)> on_preview;  // (geometry, iter), iter=-1 if unknown
    std::atomic<bool>* cancel = nullptr;  // set by caller to request cancellation
};

struct OptimizeResult {
    bool ok = false;
    bool cancelled = false;
    std::string msg;         // short status message suitable for status bar
    std::string detail;      // full diagnostic text
    std::string detail_path; // optional path to persisted full log/details
    Molecule mol;
};

// Expand a seed atom list by N bond shells (includes seeds).
std::vector<int> expand_scope(const Molecule& mol, const std::vector<int>& seeds, int shells);

const char* xtb_method_name(XtbMethod method);

// Lowest spin multiplicity consistent with the electron-count parity.
int infer_multiplicity(const Molecule& mol, int charge);

// Run geometry optimization with xTB.
OptimizeResult optimize_geometry(const Molecule& input, const OptimizeOptions& options);

// Run a rough optimization with xTB.
// If options.optimize_all == false, atoms outside active scope are frozen.
OptimizeResult optimize_with_xtb(const Molecule& input, const OptimizeOptions& options);

}  // namespace xyzedit
