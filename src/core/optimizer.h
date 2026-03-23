#pragma once

#include <functional>
#include <string>
#include <vector>

#include "core/molecule.h"

namespace xyzedit {

enum class OptimizeBackend {
    XTB,
    AIMNET2,
};

struct OptimizeOptions {
    OptimizeBackend backend = OptimizeBackend::XTB;
    bool optimize_all = false;
    std::vector<int> active_atoms;  // 0-based indices to optimize
    int neighbor_shells = 1;        // used when expanding active_atoms
    bool live_preview = false;      // stream rough intermediate geometries from xTB log
    int preview_interval_ms = 180;  // polling cadence while optimization is running
    std::function<void(const Molecule&, int)> on_preview;  // (geometry, iter), iter=-1 if unknown
};

struct OptimizeResult {
    bool ok = false;
    std::string msg;         // short status message suitable for status bar
    std::string detail;      // full diagnostic text
    std::string detail_path; // optional path to persisted full log/details
    Molecule mol;
};

// Expand a seed atom list by N bond shells (includes seeds).
std::vector<int> expand_scope(const Molecule& mol, const std::vector<int>& seeds, int shells);

const char* optimize_backend_name(OptimizeBackend backend);

// Dispatch optimizer by backend (xTB/AIMNet2).
OptimizeResult optimize_geometry(const Molecule& input, const OptimizeOptions& options);

// Run a rough optimization with xTB.
// If options.optimize_all == false, atoms outside active scope are frozen.
OptimizeResult optimize_with_xtb(const Molecule& input, const OptimizeOptions& options);

// Run a rough optimization with AIMNet2 (via Python + ASE).
// If options.optimize_all == false, atoms outside active scope are frozen.
OptimizeResult optimize_with_aimnet2(const Molecule& input, const OptimizeOptions& options);

}  // namespace xyzedit
