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

#if defined(_WIN32)
#  include <stdlib.h>  // _putenv_s
#else
#  include <signal.h>
#  include <sys/resource.h>  // getrlimit/setrlimit
#  include <sys/wait.h>
#  include <unistd.h>
#endif

#include "core/elements.h"
#include "core/string_utils.h"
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

// Run a shell command with cancellation support.
// Returns exit code, or -2 if cancelled via the cancel flag.
static int run_with_cancel(const std::string& cmd, std::atomic<bool>* cancel) {
    pid_t pid = fork();
    if (pid == 0) {
        // Child: run command via shell
        execl("/bin/sh", "sh", "-c", cmd.c_str(), nullptr);
        _exit(127);
    }
    if (pid < 0) return -1;  // fork failed

    // Parent: poll for completion + cancel
    while (true) {
        int status = 0;
        pid_t w = waitpid(pid, &status, WNOHANG);
        if (w > 0) {
            return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
        }
        if (cancel && cancel->load(std::memory_order_acquire)) {
            kill(pid, SIGTERM);
            usleep(100000);  // 100ms grace
            waitpid(pid, &status, WNOHANG);
            kill(pid, SIGKILL);
            waitpid(pid, nullptr, 0);
            return -2;  // cancelled
        }
        usleep(50000);  // 50ms poll
    }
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

const char* xtb_method_name(XtbMethod method) {
    switch (method) {
        case XtbMethod::GFN2: return "GFN2-xTB";
        case XtbMethod::GXTB: return "g-xTB";
        case XtbMethod::GFNFF:
        default: return "GFN-FF";
    }
}

int infer_multiplicity(const Molecule& mol, int charge) {
    long long electrons = -static_cast<long long>(charge);
    for (const Atom& atom : mol.atoms) electrons += atom.Z;
    return electrons % 2 == 0 ? 1 : 2;
}

OptimizeResult optimize_geometry(const Molecule& input, const OptimizeOptions& options) {
    return optimize_with_xtb(input, options);
}

// Search each PATH entry for an executable named `name`. Portable across
// POSIX (':' separator) and Windows (';' + executable extensions). Returns the
// full path, or "" if not found. Avoids shelling out to `command -v`.
static std::string find_on_path(const std::string& name) {
    const char* path_env = std::getenv("PATH");
    if (!path_env) return "";
    std::string paths = path_env;

#if defined(_WIN32)
    const char sep = ';';
    const char* exts[] = {"", ".exe", ".bat", ".cmd"};
#else
    const char sep = ':';
    const char* exts[] = {""};
#endif

    for (size_t start = 0; start <= paths.size();) {
        size_t end = paths.find(sep, start);
        if (end == std::string::npos) end = paths.size();
        std::string dir = paths.substr(start, end - start);
        start = end + 1;
        if (dir.empty()) continue;
        for (const char* ext : exts) {
            fs::path cand = fs::path(dir) / (name + ext);
            std::error_code ec;
            if (!fs::is_regular_file(cand, ec)) continue;
#if !defined(_WIN32)
            // Require at least one execute bit on POSIX.
            auto perms = fs::status(cand, ec).permissions();
            if ((perms & (fs::perms::owner_exec | fs::perms::group_exec |
                          fs::perms::others_exec)) == fs::perms::none)
                continue;
#endif
            return cand.string();
        }
    }
    return "";
}

// Resolve the xtb executable. Prefer PATH so a shipped binary uses the user's
// installed xtb; fall back to a compile-time path only if PATH has nothing
// (dev convenience — release builds should not bake in a build-machine path).
static std::string resolve_xtb_binary() {
    std::string found = find_on_path("xtb");
    if (!found.empty()) return found;
#ifdef XTB_BINARY_PATH
    std::error_code ec;
    if (fs::exists(XTB_BINARY_PATH, ec)) return XTB_BINARY_PATH;
#endif
    return "";
}

// Set an environment variable in this process; the child xtb inherits it.
static void set_env(const char* name, const std::string& value) {
#if defined(_WIN32)
    _putenv_s(name, value.c_str());
#else
    setenv(name, value.c_str(), /*overwrite=*/1);
#endif
}

// Configure xtb's OpenMP runtime before launching it: thread count from the
// options, and a fixed 4 GB stack to avoid xtb's large-molecule stack overflow.
// The child inherits our env.
static void configure_xtb_runtime(int threads) {
    if (threads < 1) threads = 1;
    std::string n = std::to_string(threads);
    set_env("OMP_NUM_THREADS", n);
    set_env("MKL_NUM_THREADS", n);
    set_env("OMP_MAX_ACTIVE_LEVELS", "1");
    set_env("OMP_STACKSIZE", "4G");
#if !defined(_WIN32)
    // Raise the master-thread stack to the hard cap (best-effort); OMP_STACKSIZE
    // covers the worker threads. Windows sets stack size per-thread, not via rlimit.
    struct rlimit rl;
    if (getrlimit(RLIMIT_STACK, &rl) == 0 && rl.rlim_cur != rl.rlim_max) {
        rl.rlim_cur = rl.rlim_max;
        setrlimit(RLIMIT_STACK, &rl);
    }
#endif
}

OptimizeResult optimize_with_xtb(const Molecule& input, const OptimizeOptions& options) {
    OptimizeResult out;
    out.mol = input;

    if (input.empty()) {
        out.msg = "No atoms to optimize";
        return out;
    }

    // Resolve xTB binary
    std::string xtb_bin = resolve_xtb_binary();
    if (xtb_bin.empty()) {
        out.msg = "xTB not found (install via conda or add to PATH)";
        return out;
    }

    configure_xtb_runtime(options.threads);

    // Decide active scope
    std::vector<int> active;
    if (options.optimize_all) {
        active.resize(input.size());
        for (int i = 0; i < input.size(); ++i) active[i] = i;
    } else {
        active = options.active_atoms;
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

    fs::path in_xyz = work / "coord.xyz";
    fs::path out_xyz = work / "xtbopt.xyz";
    fs::path log_path = work / "xtb.log";
    fs::path inp_path = work / "xtb.inp";

    try {
        write_xyz(input, in_xyz.string());
    } catch (const std::exception& e) {
        fs::remove_all(work, ec);
        out.msg = e.what();
        return out;
    }

    // Write xTB input file (always: $opt engine; optionally: $fix constraints)
    {
        std::ofstream inp(inp_path);
        if (!inp.is_open()) {
            fs::remove_all(work, ec);
            out.msg = "Failed to write xTB input file";
            return out;
        }
        inp << "$opt\n";
        inp << "  engine=fire\n";
        inp << "$end\n";

        bool has_constraints = !options.optimize_all && !fixed.empty();
        if (has_constraints) {
            inp << "$constrain\n";
            inp << "  atoms: " << compact_index_list_1based(fixed) << "\n";
            inp << "  force constant=5.0\n";
            inp << "$end\n";
        }
    }

    // Build xTB command: xtb --input xtb.inp coord.xyz --opt <level> ...
    std::string cmd = "cd " + shell_quote(work.string()) + " && " +
                      shell_quote(xtb_bin) +
                      " --input " + shell_quote(inp_path.filename().string()) +
                      " " + shell_quote(in_xyz.filename().string()) +
                      " --opt " + options.opt_level;

    // Method flag
    switch (options.method) {
        case XtbMethod::GFN2:  cmd += " --gfn 2"; break;
        case XtbMethod::GXTB:  cmd += " --gxtb"; break;
        case XtbMethod::GFNFF:
        default:               cmd += " --gfnff"; break;
    }

    // Charge
    if (options.charge != 0) {
        cmd += " --chrg " + std::to_string(options.charge);
    }

    // Multiplicity: xTB uses --uhf = (mult - 1).
    int multiplicity = options.multiplicity > 0
        ? options.multiplicity
        : infer_multiplicity(input, options.charge);
    if (multiplicity > 1) {
        cmd += " --uhf " + std::to_string(multiplicity - 1);
    }

    cmd += " > " + shell_quote(log_path.filename().string()) + " 2>&1";

    int rc = 0;
    if (options.live_preview && options.on_preview) {
        std::atomic<bool> done{false};
        std::thread runner([&]() {
            rc = run_with_cancel(cmd, options.cancel);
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
        rc = run_with_cancel(cmd, options.cancel);
    }

    // Cancelled
    if (rc == -2) {
        fs::remove_all(work, ec);
        out.msg = "Optimization cancelled";
        out.cancelled = true;
        return out;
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

    std::string method_str = xtb_method_name(options.method);
    out.mol.modified = true;
    out.ok = true;
    out.msg = options.optimize_all ? method_str + " full optimization complete"
                                   : method_str + " partial optimization complete";

    fs::remove_all(work, ec);
    return out;
}

}  // namespace xyzedit
