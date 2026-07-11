#pragma once

#include <string>

namespace xyzedit {

// Resolve a data directory path relative to the executable.
// Tries: cwd-relative, exe-directory, exe-parent (for build/ subdirs).
std::string resolve_data_dir(const std::string& relative);

// First non-flag argv entry that is not an existing file, or "" if all exist.
// Lets main() reject a typo'd path up front instead of opening an empty window.
std::string first_missing_file(int argc, char** argv);

}  // namespace xyzedit
