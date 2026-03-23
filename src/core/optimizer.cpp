#include "core/optimizer.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cctype>
#include <climits>
#include <cstdlib>
#include <ctime>
#include <deque>
#include <filesystem>
#include <fstream>
#include <queue>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "core/elements.h"
#include "core/xyz_io.h"

namespace fs = std::filesystem;

namespace xyzedit {

static std::string shell_quote(const std::string& s) {
    std::string out = "'";
    for (char c : s) {
        if (c == '\'') out += "'\\''";
        else out += c;
    }
    out += "'";
    return out;
}

static std::string tail_file(const fs::path& p, int max_lines = 8) {
    std::ifstream in(p);
    if (!in.is_open()) return "";
    std::deque<std::string> last;
    std::string line;
    while (std::getline(in, line)) {
        last.push_back(line);
        if (static_cast<int>(last.size()) > max_lines) last.pop_front();
    }
    std::ostringstream oss;
    for (size_t i = 0; i < last.size(); ++i) {
        if (i) oss << "\n";
        oss << last[i];
    }
    return oss.str();
}

static std::string read_file(const fs::path& p) {
    std::ifstream in(p);
    if (!in.is_open()) return "";
    std::ostringstream oss;
    oss << in.rdbuf();
    return oss.str();
}

static std::string persist_error_log(const fs::path& src_log, const std::string& name) {
    std::error_code ec;
    fs::path dst_dir;
    if (const char* home = std::getenv("HOME")) {
        dst_dir = fs::path(home) / ".xyzedit" / "logs";
    } else {
        dst_dir = fs::temp_directory_path() / "xyzedit_logs";
    }
    fs::create_directories(dst_dir, ec);
    fs::path dst = dst_dir / name;
    fs::copy_file(src_log, dst, fs::copy_options::overwrite_existing, ec);
    if (ec) return "";
    return dst.string();
}

static bool apply_xyz_coords(const fs::path& path, Molecule& mol, std::string& err) {
    std::ifstream in(path);
    if (!in.is_open()) {
        err = "Cannot open xTB output: " + path.string();
        return false;
    }

    std::string line;
    if (!std::getline(in, line)) {
        err = "xTB output is empty";
        return false;
    }

    int natoms = 0;
    try { natoms = std::stoi(line); } catch (...) {
        err = "Invalid atom count in xTB output";
        return false;
    }
    if (natoms != mol.size()) {
        err = "xTB output atom count mismatch";
        return false;
    }

    // Comment line
    std::getline(in, line);

    for (int i = 0; i < natoms; ++i) {
        if (!std::getline(in, line)) {
            err = "Unexpected end of xTB output";
            return false;
        }
        std::istringstream iss(line);
        std::string sym;
        double x, y, z;
        if (!(iss >> sym >> x >> y >> z)) {
            err = "Invalid xTB coordinate line";
            return false;
        }
        int Z = element_number(sym);
        if (Z > 0) {
            mol.atoms[i].Z = Z;
            mol.atoms[i].symbol = element_symbol(Z);
        }
        mol.atoms[i].x = x;
        mol.atoms[i].y = y;
        mol.atoms[i].z = z;
    }
    return true;
}

static std::string trim_copy(const std::string& s) {
    size_t b = 0;
    while (b < s.size() && std::isspace(static_cast<unsigned char>(s[b]))) b++;
    size_t e = s.size();
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) e--;
    return s.substr(b, e - b);
}

static bool parse_int_strict(const std::string& s, int& out) {
    try {
        size_t pos = 0;
        long long v = std::stoll(s, &pos);
        if (pos != s.size()) return false;
        if (v < static_cast<long long>(INT_MIN) || v > static_cast<long long>(INT_MAX))
            return false;
        out = static_cast<int>(v);
        return true;
    } catch (...) {
        return false;
    }
}

static int parse_iter_from_comment(const std::string& comment) {
    size_t p = comment.find("iter:");
    if (p == std::string::npos) return -1;
    p += 5;
    while (p < comment.size() && std::isspace(static_cast<unsigned char>(comment[p]))) p++;
    size_t e = p;
    while (e < comment.size() && std::isdigit(static_cast<unsigned char>(comment[e]))) e++;
    if (e == p) return -1;
    int iter = -1;
    if (!parse_int_strict(comment.substr(p, e - p), iter)) return -1;
    return iter;
}

// Parse the most recent coordinate block from xtb log:
//   <natoms>
//   <comment/energy line>
//   <natoms xyz lines>
static bool parse_latest_preview_from_log(const fs::path& log_path,
                                          const Molecule& template_mol,
                                          Molecule& out_mol, int& out_iter) {
    std::ifstream in(log_path);
    if (!in.is_open()) return false;

    std::vector<std::string> lines;
    std::string line;
    while (std::getline(in, line)) lines.push_back(line);

    const int natoms = template_mol.size();
    if (natoms <= 0) return false;
    if (lines.size() < static_cast<size_t>(natoms + 2)) return false;

    for (int i = static_cast<int>(lines.size()) - natoms - 2; i >= 0; --i) {
        int n = 0;
        if (!parse_int_strict(trim_copy(lines[i]), n) || n != natoms) continue;

        Molecule candidate = template_mol;
        bool ok = true;
        for (int j = 0; j < natoms; ++j) {
            const std::string& xyz_line = lines[i + 2 + j];
            std::istringstream iss(xyz_line);
            std::string sym;
            double x, y, z;
            if (!(iss >> sym >> x >> y >> z)) {
                ok = false;
                break;
            }
            int Z = element_number(sym);
            if (Z > 0) {
                candidate.atoms[j].Z = Z;
                candidate.atoms[j].symbol = element_symbol(Z);
            }
            candidate.atoms[j].x = x;
            candidate.atoms[j].y = y;
            candidate.atoms[j].z = z;
        }
        if (!ok) continue;

        out_mol = std::move(candidate);
        out_iter = parse_iter_from_comment(lines[i + 1]);
        return true;
    }

    return false;
}

static bool parse_preview_xyz(const fs::path& path, const Molecule& mol_template,
                              Molecule& out_mol, int& out_iter) {
    std::ifstream in(path);
    if (!in.is_open()) return false;

    std::string line;
    if (!std::getline(in, line)) return false;
    int natoms = 0;
    if (!parse_int_strict(trim_copy(line), natoms)) return false;
    if (natoms != mol_template.size()) return false;

    std::string comment;
    if (!std::getline(in, comment)) return false;

    Molecule candidate = mol_template;
    for (int i = 0; i < natoms; ++i) {
        if (!std::getline(in, line)) return false;
        std::istringstream iss(line);
        std::string sym;
        double x = 0.0, y = 0.0, z = 0.0;
        if (!(iss >> sym >> x >> y >> z)) return false;
        int Z = element_number(sym);
        if (Z > 0) {
            candidate.atoms[i].Z = Z;
            candidate.atoms[i].symbol = element_symbol(Z);
        }
        candidate.atoms[i].x = x;
        candidate.atoms[i].y = y;
        candidate.atoms[i].z = z;
    }

    out_mol = std::move(candidate);
    out_iter = parse_iter_from_comment(comment);
    return true;
}

static std::string compact_index_csv_0based(const std::vector<int>& idx0) {
    if (idx0.empty()) return "";
    std::vector<int> idx = idx0;
    std::sort(idx.begin(), idx.end());
    idx.erase(std::unique(idx.begin(), idx.end()), idx.end());
    std::ostringstream oss;
    for (size_t i = 0; i < idx.size(); ++i) {
        if (i) oss << ",";
        oss << idx[i];
    }
    return oss.str();
}

static bool write_aimnet2_driver(const fs::path& script_path) {
    std::ofstream py(script_path);
    if (!py.is_open()) return false;
    py << R"PY(#!/usr/bin/env python3
import argparse
import os
import sys
import traceback

from ase.constraints import FixAtoms
from ase.optimize import BFGS

from ase.io import read, write
from aimnet.calculators import AIMNet2ASE

# Torch compile/inductor can fail on some macOS environments due linker issues.
# Keep AIMNet2 inference on eager mode unless user explicitly overrides.
os.environ.setdefault("TORCHDYNAMO_DISABLE", "1")
os.environ.setdefault("TORCH_COMPILE_DISABLE", "1")


def write_live(path, atoms, step):
    energy = atoms.get_potential_energy()
    with open(path, "w", encoding="utf-8") as f:
        f.write(f"{len(atoms)}\n")
        f.write(f"iter: {step} energy: {energy:.12f} eV\n")
        for sym, pos in zip(atoms.get_chemical_symbols(), atoms.get_positions()):
            f.write(f"{sym} {pos[0]:.10f} {pos[1]:.10f} {pos[2]:.10f}\n")


def parse_fixed(s):
    out = []
    if not s:
        return out
    for tok in s.split(","):
        tok = tok.strip()
        if not tok:
            continue
        out.append(int(tok))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--input", required=True)
    ap.add_argument("--output", required=True)
    ap.add_argument("--live", default="")
    ap.add_argument("--optlog", default="")
    ap.add_argument("--model", default="aimnet2")
    ap.add_argument("--charge", type=int, default=0)
    ap.add_argument("--mult", type=int, default=1)
    ap.add_argument("--fmax", type=float, default=0.01)
    ap.add_argument("--steps", type=int, default=300)
    ap.add_argument("--fixed", default="")
    args = ap.parse_args()

    try:
        atoms = read(args.input)
        atoms.calc = AIMNet2ASE(args.model, charge=args.charge, mult=args.mult)

        fixed_idx = parse_fixed(args.fixed)
        if fixed_idx:
            atoms.set_constraint(FixAtoms(indices=fixed_idx))

        optimizer = BFGS(atoms, logfile=(args.optlog if args.optlog else "-"))

        step = {"i": 0}

        if args.live:
            def cb():
                write_live(args.live, atoms, step["i"])
                step["i"] += 1

            cb()
            optimizer.attach(cb, interval=1)

        converged = optimizer.run(fmax=args.fmax, steps=args.steps)
        write(args.output, atoms, format="xyz")

        if args.live:
            write_live(args.live, atoms, step["i"])

        if converged:
            print("AIMNet2 optimization complete")
            return 0

        print("AIMNet2 optimization reached max steps without convergence")
        return 3
    except Exception:
        traceback.print_exc()
        return 2


if __name__ == "__main__":
    sys.exit(main())
)PY";
    return true;
}

std::vector<int> expand_scope(const Molecule& mol, const std::vector<int>& seeds, int shells) {
    if (mol.empty() || seeds.empty()) return {};

    std::vector<bool> seen(mol.size(), false);
    std::queue<std::pair<int, int>> q;  // atom, depth

    for (int s : seeds) {
        if (s >= 0 && s < mol.size() && !seen[s]) {
            seen[s] = true;
            q.push({s, 0});
        }
    }

    while (!q.empty()) {
        auto [cur, depth] = q.front();
        q.pop();
        if (depth >= shells) continue;
        for (int nb : mol.adj[cur]) {
            if (!seen[nb]) {
                seen[nb] = true;
                q.push({nb, depth + 1});
            }
        }
    }

    std::vector<int> out;
    for (int i = 0; i < mol.size(); ++i) {
        if (seen[i]) out.push_back(i);
    }
    return out;
}

static std::string compact_index_list_1based(const std::vector<int>& zero_based) {
    if (zero_based.empty()) return "";
    std::vector<int> idx = zero_based;
    std::sort(idx.begin(), idx.end());
    idx.erase(std::unique(idx.begin(), idx.end()), idx.end());

    std::ostringstream oss;
    int start = idx[0] + 1;
    int prev = idx[0] + 1;
    auto flush_range = [&](int a, int b, bool first) {
        if (!first) oss << ",";
        if (a == b) oss << a;
        else oss << a << "-" << b;
    };

    bool first = true;
    for (size_t i = 1; i < idx.size(); ++i) {
        int cur = idx[i] + 1;
        if (cur == prev + 1) {
            prev = cur;
            continue;
        }
        flush_range(start, prev, first);
        first = false;
        start = prev = cur;
    }
    flush_range(start, prev, first);
    return oss.str();
}

const char* optimize_backend_name(OptimizeBackend backend) {
    switch (backend) {
        case OptimizeBackend::AIMNET2: return "AIMNet2";
        case OptimizeBackend::XTB:
        default: return "xTB";
    }
}

OptimizeResult optimize_geometry(const Molecule& input, const OptimizeOptions& options) {
    switch (options.backend) {
        case OptimizeBackend::AIMNET2:
            return optimize_with_aimnet2(input, options);
        case OptimizeBackend::XTB:
        default:
            return optimize_with_xtb(input, options);
    }
}

OptimizeResult optimize_with_xtb(const Molecule& input, const OptimizeOptions& options) {
    OptimizeResult out;
    out.mol = input;

    if (input.empty()) {
        out.msg = "No atoms to optimize";
        return out;
    }

    // xTB availability
    if (std::system("command -v xtb >/dev/null 2>&1") != 0) {
        out.msg = "xTB not found in PATH";
        return out;
    }

    // Decide active scope
    std::vector<int> active;
    if (options.optimize_all) {
        active.resize(input.size());
        for (int i = 0; i < input.size(); ++i) active[i] = i;
    } else {
        active = expand_scope(input, options.active_atoms, std::max(0, options.neighbor_shells));
        if (active.empty()) {
            out.msg = "No active atoms for partial optimization";
            return out;
        }
    }

    std::set<int> active_set(active.begin(), active.end());
    std::vector<int> fixed;
    fixed.reserve(input.size());
    for (int i = 0; i < input.size(); ++i) {
        if (!active_set.count(i)) fixed.push_back(i);
    }

    // Build temp workspace
    fs::path work = fs::temp_directory_path() /
                    ("xyzedit_xtb_" + std::to_string(std::rand()) +
                     "_" + std::to_string(std::time(nullptr)));
    std::error_code ec;
    fs::create_directories(work, ec);
    if (ec) {
        out.msg = "Failed to create temp directory";
        return out;
    }

    fs::path in_xyz = work / "input.xyz";
    fs::path out_xyz = work / "xtbopt.xyz";
    fs::path log_path = work / "xtb.log";
    fs::path xcontrol = work / "xcontrol.inp";

    try {
        write_xyz(input, in_xyz.string());
    } catch (const std::exception& e) {
        fs::remove_all(work, ec);
        out.msg = e.what();
        return out;
    }

    bool has_constraints = !options.optimize_all && !fixed.empty();
    if (has_constraints) {
        std::ofstream xc(xcontrol);
        if (!xc.is_open()) {
            fs::remove_all(work, ec);
            out.msg = "Failed to write xTB constraints";
            return out;
        }
        xc << "$fix\n";
        xc << "  atoms: " << compact_index_list_1based(fixed) << "\n";
        xc << "$end\n";
    }

    std::string cmd = "cd " + shell_quote(work.string()) + " && xtb " +
                      shell_quote(in_xyz.filename().string()) + " --opt";
    if (has_constraints) {
        cmd += " --input " + shell_quote(xcontrol.filename().string());
    }
    cmd += " > " + shell_quote(log_path.filename().string()) + " 2>&1";

    int rc = 0;
    if (options.live_preview && options.on_preview) {
        std::atomic<bool> done{false};
        std::thread runner([&]() {
            rc = std::system(cmd.c_str());
            done.store(true, std::memory_order_release);
        });

        std::uintmax_t last_size = 0;
        int last_iter = -1;
        while (!done.load(std::memory_order_acquire)) {
            std::error_code sec;
            if (fs::exists(log_path, sec) && !sec) {
                std::uintmax_t sz = fs::file_size(log_path, sec);
                if (!sec && sz != last_size) {
                    last_size = sz;
                    Molecule preview;
                    int iter = -1;
                    if (parse_latest_preview_from_log(log_path, input, preview, iter)) {
                        bool emit = (iter < 0) || (iter > last_iter);
                        if (emit) {
                            if (iter > last_iter) last_iter = iter;
                            try {
                                options.on_preview(preview, iter);
                            } catch (...) {
                                // Keep optimizer robust if callback throws.
                            }
                        }
                    }
                }
            }
            std::this_thread::sleep_for(
                std::chrono::milliseconds(std::max(60, options.preview_interval_ms)));
        }

        runner.join();

        Molecule preview;
        int iter = -1;
        if (parse_latest_preview_from_log(log_path, input, preview, iter)) {
            bool emit = (iter < 0) || (iter > last_iter);
            if (emit) {
                try {
                    options.on_preview(preview, iter);
                } catch (...) {
                    // Ignore callback failures.
                }
            }
        }
    } else {
        rc = std::system(cmd.c_str());
    }

    if (rc != 0) {
        std::string tail = tail_file(log_path, 20);
        std::string full = read_file(log_path);
        std::string persisted = persist_error_log(log_path, "xtb_last_error.log");
        fs::remove_all(work, ec);
        out.msg = "xTB optimization failed";
        out.detail_path = persisted;
        if (!persisted.empty()) out.msg += " (log: " + persisted + ")";
        out.detail = full.empty() ? tail : full;
        if (!persisted.empty()) {
            if (!out.detail.empty()) out.detail += "\n\n";
            out.detail += "Saved log: " + persisted;
        }
        if (!out.detail.empty()) out.msg += "\n" + out.detail;
        return out;
    }

    std::string parse_err;
    if (!apply_xyz_coords(out_xyz, out.mol, parse_err)) {
        fs::remove_all(work, ec);
        out.msg = parse_err;
        return out;
    }

    out.mol.modified = true;
    out.ok = true;
    out.msg = options.optimize_all ? "xTB full optimization complete"
                                   : "xTB partial optimization complete";

    fs::remove_all(work, ec);
    return out;
}

OptimizeResult optimize_with_aimnet2(const Molecule& input, const OptimizeOptions& options) {
    OptimizeResult out;
    out.mol = input;

    if (input.empty()) {
        out.msg = "No atoms to optimize";
        return out;
    }

    std::string python = "python3";
    if (const char* env_py = std::getenv("XYZEDIT_PYTHON")) {
        if (*env_py) python = env_py;
    }

    std::string python_probe = shell_quote(python) + " --version >/dev/null 2>&1";
    if (std::system(python_probe.c_str()) != 0) {
        out.msg = "Python interpreter not usable for AIMNet2 (" + python +
                  "). Set XYZEDIT_PYTHON if needed.";
        return out;
    }

    std::vector<int> active;
    if (options.optimize_all) {
        active.resize(input.size());
        for (int i = 0; i < input.size(); ++i) active[i] = i;
    } else {
        active = expand_scope(input, options.active_atoms, std::max(0, options.neighbor_shells));
        if (active.empty()) {
            out.msg = "No active atoms for partial optimization";
            return out;
        }
    }

    std::set<int> active_set(active.begin(), active.end());
    std::vector<int> fixed;
    fixed.reserve(input.size());
    for (int i = 0; i < input.size(); ++i) {
        if (!active_set.count(i)) fixed.push_back(i);
    }

    fs::path work = fs::temp_directory_path() /
                    ("xyzedit_aimnet2_" + std::to_string(std::rand()) +
                     "_" + std::to_string(std::time(nullptr)));
    std::error_code ec;
    fs::create_directories(work, ec);
    if (ec) {
        out.msg = "Failed to create temp directory";
        return out;
    }

    fs::path in_xyz = work / "input.xyz";
    fs::path out_xyz = work / "aimnet2_opt.xyz";
    fs::path live_xyz = work / "aimnet2_live.xyz";
    fs::path log_path = work / "aimnet2.log";
    fs::path opt_log_path = work / "aimnet2_opt.log";
    fs::path script_path = work / "aimnet2_driver.py";

    try {
        write_xyz(input, in_xyz.string());
    } catch (const std::exception& e) {
        fs::remove_all(work, ec);
        out.msg = e.what();
        return out;
    }

    if (!write_aimnet2_driver(script_path)) {
        fs::remove_all(work, ec);
        out.msg = "Failed to write AIMNet2 helper script";
        return out;
    }

    std::string cmd = "cd " + shell_quote(work.string()) + " && " +
                      "TORCHDYNAMO_DISABLE=1 TORCH_COMPILE_DISABLE=1 " +
                      shell_quote(python) + " " + shell_quote(script_path.filename().string()) +
                      " --input " + shell_quote(in_xyz.filename().string()) +
                      " --output " + shell_quote(out_xyz.filename().string()) +
                      " --model aimnet2 --charge 0 --mult 1 --fmax 0.01 --steps 300 " +
                      " --optlog " + shell_quote(opt_log_path.filename().string());

    if (!options.optimize_all && !fixed.empty()) {
        cmd += " --fixed " + shell_quote(compact_index_csv_0based(fixed));
    }
    if (options.live_preview && options.on_preview) {
        cmd += " --live " + shell_quote(live_xyz.filename().string());
    }
    cmd += " > " + shell_quote(log_path.filename().string()) + " 2>&1";

    int rc = 0;
    if (options.live_preview && options.on_preview) {
        std::atomic<bool> done{false};
        std::thread runner([&]() {
            rc = std::system(cmd.c_str());
            done.store(true, std::memory_order_release);
        });

        int last_iter = -1;
        while (!done.load(std::memory_order_acquire)) {
            std::error_code sec;
            if (fs::exists(live_xyz, sec) && !sec) {
                Molecule preview;
                int iter = -1;
                if (parse_preview_xyz(live_xyz, input, preview, iter)) {
                    bool emit = (iter >= 0 && iter > last_iter);
                    if (emit) {
                        last_iter = iter;
                        try {
                            options.on_preview(preview, iter);
                        } catch (...) {
                            // Keep optimizer robust if callback throws.
                        }
                    }
                }
            }
            std::this_thread::sleep_for(
                std::chrono::milliseconds(std::max(60, options.preview_interval_ms)));
        }
        runner.join();

        Molecule preview;
        int iter = -1;
        if (parse_preview_xyz(live_xyz, input, preview, iter) && iter > last_iter) {
            try {
                options.on_preview(preview, iter);
            } catch (...) {
                // Ignore callback failures.
            }
        }
    } else {
        rc = std::system(cmd.c_str());
    }

    if (rc != 0) {
        std::string full = read_file(log_path);
        std::string tail = tail_file(log_path, 40);
        std::string persisted = persist_error_log(log_path, "aimnet2_last_error.log");
        fs::remove_all(work, ec);

        out.msg = "AIMNet2 optimization failed";
        out.detail_path = persisted;
        if (!persisted.empty()) out.msg += " (log: " + persisted + ")";

        out.detail = full.empty() ? tail : full;
        if (out.detail.find("No module named 'aimnet'") != std::string::npos ||
            out.detail.find("No module named \"aimnet\"") != std::string::npos) {
            out.detail += "\nHint: install AIMNet2 with `python3 -m pip install \"aimnet[ase]\"`";
        } else if (out.detail.find("No module named 'ase'") != std::string::npos ||
                   out.detail.find("No module named \"ase\"") != std::string::npos) {
            out.detail += "\nHint: install ASE with `python3 -m pip install ase`";
        } else if (out.detail.find("nvalchemiops.interactions.dispersion.dftd3") != std::string::npos) {
            out.detail += "\nHint: pin ops package to API-compatible version:"
                          "\n  `python3 -m pip install --upgrade --force-reinstall "
                          "\"nvalchemi-toolkit-ops==0.2.0\"`";
        } else if (out.detail.find("Numba needs NumPy 2.0 or less") != std::string::npos) {
            out.detail += "\nHint: use a fresh Python 3.11/3.12 env with compatible pins, then install "
                          "`python3 -m pip install \"aimnet[ase]\"`";
        }
        out.detail += "\nTip: AIMNet2 supports Python 3.11/3.12.";
        out.detail += "\nTip: set XYZEDIT_PYTHON to a dedicated env interpreter if needed.";
        if (!persisted.empty()) {
            if (!out.detail.empty()) out.detail += "\n\n";
            out.detail += "Saved log: " + persisted;
        }
        if (!out.detail.empty()) out.msg += "\n" + out.detail;
        return out;
    }

    std::string parse_err;
    if (!apply_xyz_coords(out_xyz, out.mol, parse_err)) {
        fs::remove_all(work, ec);
        out.msg = parse_err;
        return out;
    }

    out.mol.modified = true;
    out.ok = true;
    out.msg = options.optimize_all ? "AIMNet2 full optimization complete"
                                   : "AIMNet2 partial optimization complete";

    fs::remove_all(work, ec);
    return out;
}

}  // namespace xyzedit
