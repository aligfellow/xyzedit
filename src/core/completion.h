#pragma once

#include <optional>
#include <string>
#include <vector>

namespace xyzedit {

// True if s contains glob wildcards ('*' or '?').
bool has_wildcards(const std::string& s);

// Expand a leading "~" / "~/..." to $HOME (no-op if HOME is unset or ~user form).
std::string expand_tilde(const std::string& path);

// Expand a glob pattern ('*'/'?', matched per path component) to sorted .xyz file
// paths. A pattern without wildcards passes through as-is (existence is the
// opener's problem); with wildcards, no matches yields an empty vector.
std::vector<std::string> expand_xyz_glob(const std::string& pattern);

// Bash-style Tab completion for the ':' command bar, shared by both frontends.
// First Tab extends the last token to the longest common prefix of its matches;
// further Tabs cycle through them. :e/:edit/:w/:write complete directories and
// .xyz files; :f/:frag complete fragment names. Names starting with '.' or "__"
// are skipped unless the typed prefix opts in ('.' / '_') — see hidden_mismatch.
// A token holding wildcards expands in place to all matching files (zsh-style).
class CmdCompleter {
public:
    void set_fragments_dir(const std::string& dir) { fragments_dir_ = dir; }

    // text = the command line without the leading ':'. Returns the replacement
    // line, or nullopt when no completion applies.
    std::optional<std::string> next(const std::string& text);

    // Forget the match list (call when the user edits the line).
    void reset();

private:
    std::string fragments_dir_;
    std::vector<std::string> matches_;  // candidates for the token being completed
    std::string base_;                  // line up to that token
    std::string last_emitted_;          // line we produced; anything else -> recompute
    int idx_ = -1;                      // cycling position in matches_
};

}  // namespace xyzedit
