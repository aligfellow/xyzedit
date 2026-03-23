#pragma once

#include <string>

namespace xyzedit {

// Resolve a data directory path relative to the executable.
// Tries: cwd-relative, exe-directory, exe-parent (for build/ subdirs).
std::string resolve_data_dir(const std::string& relative);

}  // namespace xyzedit
