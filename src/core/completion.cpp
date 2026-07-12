#include "core/completion.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <system_error>

#include "core/fragments.h"

namespace fs = std::filesystem;

namespace xyzedit {

bool has_wildcards(const std::string& s) {
    return s.find_first_of("*?") != std::string::npos;
}

std::string expand_tilde(const std::string& path) {
    if (path.empty() || path[0] != '~') return path;
    if (path.size() > 1 && path[1] != '/') return path;  // ~user form unsupported
    const char* home = std::getenv("HOME");
    if (!home || !*home) return path;
    return home + path.substr(1);
}

namespace {

// Classic '*'/'?' matcher with backtracking (single path component, no '/').
bool glob_match(const std::string& pat, const std::string& str) {
    size_t p = 0, s = 0, star = std::string::npos, star_s = 0;
    while (s < str.size()) {
        if (p < pat.size() && (pat[p] == '?' || pat[p] == str[s])) { ++p; ++s; }
        else if (p < pat.size() && pat[p] == '*') { star = p++; star_s = s; }
        else if (star != std::string::npos) { p = star + 1; s = ++star_s; }
        else return false;
    }
    while (p < pat.size() && pat[p] == '*') ++p;
    return p == pat.size();
}

std::string join_path(const std::string& dir, const std::string& name) {
    if (dir.empty()) return name;
    if (dir.back() == '/') return dir + name;
    return dir + "/" + name;
}

bool is_xyz(const fs::path& p) { return p.extension() == ".xyz"; }

// Names starting with '.' (unix hidden) or "__" (tooling junk: __pycache__,
// __MACOSX, ...) stay hidden unless the pattern/prefix opts in with a leading
// '.' / '_', like bash dotfiles. One rule for completion and globs alike.
bool hidden_mismatch(const std::string& pat, const std::string& name) {
    if (name.empty()) return false;
    if (name[0] == '.') return pat.empty() || pat[0] != '.';
    if (name.starts_with("__")) return pat.empty() || pat[0] != '_';
    return false;
}

// Completion candidates for a path prefix: subdirectories (trailing '/') and
// .xyz files. Candidates keep the token's directory part exactly as typed.
std::vector<std::string> path_candidates(const std::string& token) {
    size_t slash = token.rfind('/');
    std::string dir_part = (slash == std::string::npos) ? "" : token.substr(0, slash + 1);
    std::string base = (slash == std::string::npos) ? token : token.substr(slash + 1);
    std::string fs_dir = expand_tilde(dir_part);
    if (fs_dir.empty()) fs_dir = ".";

    std::vector<std::string> out;
    std::error_code ec;
    fs::directory_iterator it(fs_dir, ec);
    if (ec) return out;
    for (const auto& entry : it) {
        std::string name = entry.path().filename().string();
        if (!name.starts_with(base) || hidden_mismatch(base, name)) continue;
        std::error_code tec;
        if (entry.is_directory(tec)) out.push_back(dir_part + name + "/");
        else if (entry.is_regular_file(tec) && is_xyz(entry.path()))
            out.push_back(dir_part + name);
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::string common_prefix(const std::vector<std::string>& v) {
    std::string p = v.front();
    for (const auto& s : v) {
        size_t i = 0;
        while (i < p.size() && i < s.size() && p[i] == s[i]) ++i;
        p.resize(i);
    }
    return p;
}

}  // namespace

std::vector<std::string> expand_xyz_glob(const std::string& pattern) {
    std::string pat = expand_tilde(pattern);
    if (!has_wildcards(pat)) return {pat};

    std::vector<std::string> comps;
    std::string cur;
    for (char c : pat) {
        if (c == '/') { if (!cur.empty()) comps.push_back(cur); cur.clear(); }
        else cur += c;
    }
    if (!cur.empty()) comps.push_back(cur);
    if (comps.empty()) return {};

    // Walk the pattern one component at a time, fanning out on wildcards.
    std::vector<std::string> frontier{pat[0] == '/' ? std::string("/") : std::string()};
    for (size_t ci = 0; ci < comps.size(); ++ci) {
        const std::string& c = comps[ci];
        const bool last = (ci + 1 == comps.size());
        std::vector<std::string> next;
        for (const std::string& dir : frontier) {
            std::error_code ec;
            if (!has_wildcards(c)) {
                // Literal component: the user named it, so don't require .xyz.
                std::string p = join_path(dir, c);
                if (last ? fs::is_regular_file(p, ec) : fs::is_directory(p, ec))
                    next.push_back(p);
                continue;
            }
            fs::directory_iterator it(dir.empty() ? "." : dir, ec);
            if (ec) continue;
            for (const auto& entry : it) {
                std::string name = entry.path().filename().string();
                if (hidden_mismatch(c, name) || !glob_match(c, name)) continue;
                std::error_code tec;
                if (last) {
                    if (entry.is_regular_file(tec) && is_xyz(entry.path()))
                        next.push_back(join_path(dir, name));
                } else if (entry.is_directory(tec)) {
                    next.push_back(join_path(dir, name));
                }
            }
        }
        frontier = std::move(next);
        if (frontier.empty()) return {};
    }
    std::sort(frontier.begin(), frontier.end());
    return frontier;
}

void CmdCompleter::reset() {
    matches_.clear();
    base_.clear();
    last_emitted_.clear();
    idx_ = -1;
}

std::optional<std::string> CmdCompleter::next(const std::string& text) {
    if (text != last_emitted_ || matches_.empty()) {
        reset();
        size_t sp = text.find(' ');
        if (sp == std::string::npos) return std::nullopt;  // no argument yet
        std::string verb = text.substr(0, sp);
        size_t last_sp = text.rfind(' ');
        base_ = text.substr(0, last_sp + 1);
        std::string token = text.substr(last_sp + 1);

        if (verb == "f" || verb == "frag") {
            for (const auto& n : list_fragments(fragments_dir_))
                if (n.starts_with(token)) matches_.push_back(n);
        } else if (verb == "e" || verb == "edit" || verb == "w" || verb == "write") {
            if (has_wildcards(token)) {
                // Expand the glob in place so the user sees what will open.
                std::string line = base_;
                auto files = expand_xyz_glob(token);
                if (files.empty()) return std::nullopt;
                for (size_t i = 0; i < files.size(); ++i)
                    line += (i ? " " : "") + files[i];
                last_emitted_ = line;
                return line;
            }
            matches_ = path_candidates(token);
        } else {
            return std::nullopt;
        }
        if (matches_.empty()) return std::nullopt;

        std::string lcp = common_prefix(matches_);
        if (lcp.size() > token.size()) {
            last_emitted_ = base_ + lcp;
            // A unique match is final: forget it so the next Tab re-lists (this
            // is what steps into a just-completed directory).
            if (matches_.size() == 1) matches_.clear();
            return last_emitted_;
        }
        // Ambiguous with no progress: fall through and cycle the candidates.
    }

    idx_ = (idx_ + 1) % static_cast<int>(matches_.size());
    last_emitted_ = base_ + matches_[idx_];
    if (matches_.size() == 1) matches_.clear();
    return last_emitted_;
}

}  // namespace xyzedit
