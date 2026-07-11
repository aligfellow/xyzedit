#include "core/paths.h"

#include <filesystem>
#include <system_error>

#if defined(_WIN32)
#  include <windows.h>
#elif defined(__APPLE__)
#  include <mach-o/dyld.h>
#  include <vector>
#endif

namespace fs = std::filesystem;

namespace xyzedit {

namespace {

// Absolute path to the running executable, or empty on failure.
// Linux: /proc/self/exe, macOS: _NSGetExecutablePath, Windows: GetModuleFileNameW.
fs::path platform_executable_path() {
#if defined(_WIN32)
    std::wstring buf(MAX_PATH, L'\0');
    for (;;) {
        DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
        if (n == 0) return {};
        if (n < buf.size()) {  // fit: n excludes the null terminator
            buf.resize(n);
            break;
        }
        buf.resize(buf.size() * 2);  // truncated; grow and retry
    }
    return fs::path(buf);
#elif defined(__APPLE__)
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);  // first call reports required size
    std::vector<char> buf(size);
    if (_NSGetExecutablePath(buf.data(), &size) != 0) return {};
    std::error_code ec;
    fs::path p = fs::canonical(fs::path(buf.data()), ec);  // resolve symlinks/..
    return ec ? fs::path(buf.data()) : p;
#else  // Linux and other /proc-based systems
    std::error_code ec;
    fs::path p = fs::read_symlink("/proc/self/exe", ec);
    return ec ? fs::path{} : p;
#endif
}

// Strip a leading "data/" component from a relative path
// (e.g. "data/fragments" -> "fragments") for the installed share/ layout.
fs::path strip_data_prefix(const fs::path& rel) {
    auto it = rel.begin();
    if (it == rel.end() || *it != fs::path("data")) return rel;
    fs::path sub;
    for (++it; it != rel.end(); ++it) sub /= *it;
    return sub;
}

}  // namespace

std::string resolve_data_dir(const std::string& relative) {
    // 1. cwd-relative (dev convenience: running from the repo root).
    std::error_code ec;
    if (fs::exists(relative, ec)) return relative;

    fs::path exe = platform_executable_path();
    if (exe.empty()) return relative;  // fallback to original
    fs::path exe_dir = exe.parent_path();
    fs::path sub = strip_data_prefix(fs::path(relative));

    // 2. Search installed and dev layouts, in order of specificity.
    const fs::path candidates[] = {
        exe_dir / relative,                        // data/ sits next to the binary
        exe_dir.parent_path() / relative,          // build/ dev layout: exe in build/, data/ in parent
        exe_dir.parent_path() / "share" / "xyzedit" / sub,  // installed: <prefix>/bin + <prefix>/share/xyzedit
    };
    for (const auto& c : candidates) {
        if (fs::exists(c, ec)) return c.string();
    }

    return relative;  // fallback to original
}

std::string first_missing_file(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        if (argv[i][0] == '-') continue;
        std::error_code ec;
        if (!fs::exists(argv[i], ec)) return argv[i];
    }
    return "";
}

}  // namespace xyzedit
