#include "core/paths.h"

#include <filesystem>

namespace fs = std::filesystem;

namespace xyzedit {

std::string resolve_data_dir(const std::string& relative) {
    // 1. Relative to cwd
    if (fs::exists(relative)) return relative;

    // 2. Relative to executable location
    std::error_code ec;
    auto exe = fs::read_symlink("/proc/self/exe", ec);
    if (!ec) {
        auto exe_dir = exe.parent_path();
        auto candidate = exe_dir / relative;
        if (fs::exists(candidate)) return candidate.string();
        // Parent directory (e.g., running from build/)
        candidate = exe_dir.parent_path() / relative;
        if (fs::exists(candidate)) return candidate.string();
    }

    return relative;  // fallback to original
}

}  // namespace xyzedit
