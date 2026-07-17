#include "core/commands.h"

#include <cmath>
#include <set>
#include <sstream>

#include "core/string_utils.h"

namespace xyzedit {

static bool is_finite_number(const std::string& value) {
    try {
        size_t pos = 0;
        double parsed = std::stod(value, &pos);
        return pos == value.size() && std::isfinite(parsed);
    } catch (...) {
        return false;
    }
}

static bool parse_selection_token(const std::string& token, std::vector<int>& out, std::set<int>& seen,
                                  std::string& err) {
    std::string seg = trim_copy(token);
    if (seg.empty()) return true;  // allow empty segments from whitespace around commas

    size_t dash = seg.find('-');
    bool is_range = (dash != std::string::npos && dash > 0 && dash + 1 < seg.size() &&
                     seg.find('-', dash + 1) == std::string::npos);
    if (is_range) {
        int a = 0, b = 0;
        if (!parse_int_strict(seg.substr(0, dash), a) ||
            !parse_int_strict(seg.substr(dash + 1), b)) {
            err = "Invalid :s range '" + seg + "'";
            return false;
        }
        if (b < a) {
            err = "Invalid :s range '" + seg + "' (use low-high)";
            return false;
        }
        if (b - a > 100000) {
            err = "Range too large in :s";
            return false;
        }
        for (int i = a; i <= b; ++i) {
            if (seen.insert(i).second) out.push_back(i);
        }
        return true;
    }

    int idx = 0;
    if (!parse_int_strict(seg, idx)) {
        err = "Invalid :s token '" + seg + "'";
        return false;
    }
    if (seen.insert(idx).second) out.push_back(idx);
    return true;
}

static bool parse_selection_args(const std::vector<std::string>& args, std::vector<int>& out,
                                 std::string& err) {
    std::set<int> seen;
    for (const std::string& arg : args) {
        size_t start = 0;
        while (start <= arg.size()) {
            size_t comma = arg.find(',', start);
            std::string token = (comma == std::string::npos)
                ? arg.substr(start)
                : arg.substr(start, comma - start);
            if (!parse_selection_token(token, out, seen, err)) return false;
            if (comma == std::string::npos) break;
            start = comma + 1;
        }
    }
    if (out.empty()) {
        err = "Usage: :s i [i...] | :s 1-5 | :s 1,3,8";
        return false;
    }
    return true;
}

// --- Command registry ---------------------------------------------------------

const std::vector<CommandSpec>& command_specs() {
    static const std::vector<CommandSpec> specs = {
        {CmdType::DIST,     {"d", "dist"},      ":d i j [value]",     "Distance (query or set)",                "Geometry"},
        {CmdType::ANGLE,    {"a", "ang"},       ":a i j k [value]",   "Angle (query or set)",                   "Geometry"},
        {CmdType::TORSION,  {"t", "tor"},       ":t i j k l [value]", "Torsion (query or set)",                 "Geometry"},
        {CmdType::BOND,     {"b", "bond"},      ":b [i j] | i *",     "Toggle bond, or :b i * for all of atom i","Edit"},
        {CmdType::REDETECT, {"bonds", "redetect"}, ":bonds",          "Re-detect all bonds from geometry",      "Edit"},
        {CmdType::SELECT,   {"s", "sel"},       ":s i [i...]",        "Select (:s 1-5, :s *, :s none)",         "Edit"},
        {CmdType::CHANGE,   {"swap"},           ":swap sym [i]",      "Swap element in place (no target: click atoms)", "Edit"},
        {CmdType::ADD_H,    {"ah", "addh"},     ":ah [i...]",         "Add hydrogen",                           "Edit"},
        {CmdType::DEL_H,    {"dh", "delh"},     ":dh [i...]",         "Remove hydrogen",                        "Edit"},
        {CmdType::DELETE,   {"del"},            ":del [i...] | *",    "Delete atoms",                           "Edit"},
        {CmdType::INVERT,   {"i", "inv", "invert"}, ":i [center [i j]]","Invert stereocenter",                  "Edit"},
        {CmdType::MIRROR,   {"mi", "mir", "mirror"}, ":mi",           "Mirror the molecule (enantiomer)",       "Edit"},
        {CmdType::ADD_ATOM, {"atom"},           ":atom sym [i]",      "Generate saturated atom fragment",       "Fragment"},
        {CmdType::SMILES,   {"smi"},            ":smi [SMILES]",      "Load SMILES fragment / output SMILES",   "Fragment"},
        {CmdType::FRAG,     {"f", "frag"},      ":f name|help|clear", "Load/list/clear XYZ fragment",           "Fragment"},
        {CmdType::HOT,      {"h", "hot"},       ":h [i]",             "Set hot atom / cycle expendable H",      "Fragment"},
        {CmdType::HOT_DEL,  {"hh"},             ":hh [i]",            "Set hot atom / cycle heavy expendable",  "Fragment"},
        {CmdType::MERGE,    {"m", "merge"},     ":m [i]",             "Merge fragment at atom",                 "Fragment"},
        {CmdType::ADD_FRAGMENT, {"add"},         ":add [x y z]",       "Place fragment without bonding",         "Fragment"},
        {CmdType::OPT,      {"opt", "o"},       ":o [all] [gfnff|gfn2|gxtb] [n=N] [c=N] [m=N] [l=level]", "Geometry optimization (xTB)", "File"},
        {CmdType::WRITE,    {"w", "write"},     ":w [file]",          "Save",                                   "File"},
        {CmdType::EDIT,     {"e", "edit"},      ":e file(s)",         "Open (Tab completes; globs: :e f*.xyz)", "File"},
        {CmdType::NEXT,     {"n", "next"},      ":n [N]",             "Next frame/file (step N)",               "File"},
        {CmdType::PREV,     {"p", "prev", "N", "Next", "previous"}, ":p [N]", "Prev frame/file (step N)",       "File"},
        {CmdType::JUMP,     {"j", "jump"},      ":j N",               "Jump to frame N (1-based)",              "File"},
        {CmdType::READ,     {"r", "read"},      ":read",              "Toggle read mode (view frames)",         "File"},
        {CmdType::PLAY,     {"play"},           ":play [fps]",        "Play frames (Space in read mode)",       "File"},
        {CmdType::SIDEBAR,  {"sb", "sidebar"},  ":sb",                "Toggle sidebar",                         "File"},
        {CmdType::QUIT,     {"q", "quit", "q!", "wq"}, ":q / :q! / :wq", "Quit / force / save+quit",            "File"},
        {CmdType::HELP,     {"help"},           ":help",              "Show commands",                          "File"},
    };
    return specs;
}

const CommandSpec* find_command(const std::string& verb) {
    for (const auto& s : command_specs())
        for (const auto& v : s.verbs)
            if (v == verb) return &s;
    return nullptr;
}

std::string command_summary() {
    std::string out;
    for (const auto& s : command_specs()) {
        if (!out.empty()) out += ' ';
        out += ':' + s.verbs[0];
    }
    return out;
}

std::string command_help_block() {
    std::string out;
    for (const auto& s : command_specs()) {
        std::string line = "  " + s.usage;
        if (line.size() < 38) line.append(38 - line.size(), ' ');
        else line += "  ";
        line += s.help + "\n";
        out += line;
    }
    return out;
}

// Per-command argument validation, keyed by resolved type. `verb` is the exact verb
// that matched (needed for the :q!/:wq variants).
static void validate_command(const std::string& verb, Command& cmd) {
    switch (cmd.type) {
        case CmdType::QUIT:
            if (verb == "q!") cmd.args.push_back("!");
            else if (verb == "wq") cmd.args.push_back("wq");
            break;

        case CmdType::WRITE:
            if (cmd.args.size() > 1) cmd.error = "Usage: :w [filename]";
            break;

        case CmdType::EDIT:
            if (cmd.args.empty()) cmd.error = "Usage: :e <file(s)> (globs ok: :e f*.xyz)";
            break;

        case CmdType::NEXT:
        case CmdType::PREV: {
            const std::string u = (cmd.type == CmdType::NEXT) ? "Usage: :n [N]" : "Usage: :p [N]";
            if (cmd.args.size() > 1) cmd.error = u;
            else if (cmd.args.size() == 1) {
                int step;
                if (!parse_int_strict(cmd.args[0], step) || step <= 0)
                    cmd.error = u + " (N must be a positive integer)";
            }
            break;
        }

        case CmdType::JUMP: {
            int n;
            if (cmd.args.size() != 1 || !parse_int_strict(cmd.args[0], n) || n <= 0)
                cmd.error = "Usage: :j N (jump to frame N, N >= 1)";
            break;
        }

        case CmdType::READ:
            if (!cmd.args.empty()) cmd.error = "Usage: :read";
            break;

        case CmdType::SIDEBAR:
            if (!cmd.args.empty()) cmd.error = "Usage: :sb";
            break;

        case CmdType::PLAY:
            if (cmd.args.size() > 1 || (cmd.args.size() == 1 && !is_num(cmd.args[0])))
                cmd.error = "Usage: :play [fps]";
            break;

        case CmdType::DIST:
            if (cmd.args.size() == 2) {
                if (!is_int(cmd.args[0]) || !is_int(cmd.args[1]))
                    cmd.error = "Atom indices must be integers";
            } else if (cmd.args.size() == 3) {
                if (!is_int(cmd.args[0]) || !is_int(cmd.args[1]))
                    cmd.error = "Atom indices must be integers";
                else if (!is_num(cmd.args[2]))
                    cmd.error = "Distance must be a number";
            } else {
                cmd.error = "Usage: :d i j [value]";
            }
            break;

        case CmdType::ANGLE:
            if (cmd.args.size() == 3) {
                for (auto& x : cmd.args) if (!is_int(x)) { cmd.error = "Indices must be integers"; break; }
            } else if (cmd.args.size() == 4) {
                for (int i = 0; i < 3; ++i) if (!is_int(cmd.args[i])) { cmd.error = "Indices must be integers"; break; }
                if (cmd.error.empty() && !is_num(cmd.args[3])) cmd.error = "Angle must be a number";
            } else {
                cmd.error = "Usage: :a i j k [value]";
            }
            break;

        case CmdType::TORSION:
            if (cmd.args.size() == 4) {
                for (auto& x : cmd.args) if (!is_int(x)) { cmd.error = "Indices must be integers"; break; }
            } else if (cmd.args.size() == 5) {
                for (int i = 0; i < 4; ++i) if (!is_int(cmd.args[i])) { cmd.error = "Indices must be integers"; break; }
                if (cmd.error.empty() && !is_num(cmd.args[4])) cmd.error = "Torsion must be a number";
            } else {
                cmd.error = "Usage: :t i j k l [value]";
            }
            break;

        case CmdType::BOND:
            if (cmd.args.size() == 2) {
                if (!is_int(cmd.args[0]) || (cmd.args[1] != "*" && !is_int(cmd.args[1])))
                    cmd.error = "Usage: :b i j  or  :b i *";
            } else if (cmd.args.size() != 0) {
                cmd.error = "Usage: :b [i j] or :b i *";
            }
            break;

        case CmdType::REDETECT:
            if (!cmd.args.empty()) cmd.error = "Usage: :bonds";
            break;

        case CmdType::DELETE:
            if (!(cmd.args.size() == 1 && cmd.args[0] == "*")) {
                for (auto& x : cmd.args) if (!is_int(x)) { cmd.error = "Indices must be integers"; break; }
            }
            break;

        case CmdType::CHANGE:
            if (cmd.args.empty()) cmd.error = "Usage: :swap sym [i]";
            if (cmd.args.size() >= 2 && !is_int(cmd.args[1])) cmd.error = "Index must be integer";
            if (cmd.args.size() > 2) cmd.error = "Usage: :swap sym [i]";
            break;

        case CmdType::ADD_ATOM:
            if (cmd.args.empty()) cmd.error = "Usage: :atom sym [i]";
            if (cmd.args.size() >= 2 && !is_int(cmd.args[1])) cmd.error = "Index must be integer";
            if (cmd.args.size() > 2) cmd.error = "Usage: :atom sym [i]";
            break;

        case CmdType::HOT:
            if (cmd.args.size() == 1 && !is_int(cmd.args[0])) cmd.error = "Index must be integer";
            if (cmd.args.size() > 1) cmd.error = "Usage: :h [i]";
            break;

        case CmdType::HOT_DEL:
            if (cmd.args.size() == 1 && !is_int(cmd.args[0])) cmd.error = "Index must be integer";
            if (cmd.args.size() > 1) cmd.error = "Usage: :hh [i]";
            break;

        case CmdType::MERGE:
            if (cmd.args.size() > 1) cmd.error = "Usage: :m [i]";
            else if (cmd.args.size() == 1 && !is_int(cmd.args[0])) cmd.error = "Index must be integer";
            break;

        case CmdType::ADD_FRAGMENT:
            if (!cmd.args.empty() && cmd.args.size() != 3) {
                cmd.error = "Usage: :add [x y z]";
            } else {
                for (const auto& arg : cmd.args)
                    if (!is_finite_number(arg)) { cmd.error = "Coordinates must be finite numbers"; break; }
            }
            break;

        case CmdType::INVERT:
            if (cmd.args.size() == 2 || cmd.args.size() > 3) {
                cmd.error = "Usage: :i [center [idx1 idx2]]";
            } else {
                for (auto& x : cmd.args) if (!is_int(x)) { cmd.error = "Indices must be integers"; break; }
            }
            break;

        case CmdType::MIRROR:
            if (!cmd.args.empty()) cmd.error = "Usage: :mi";
            break;

        case CmdType::SELECT:
            if (cmd.args.empty()) {
                cmd.error = "Usage: :s i [i...] | :s 1-5 | :s * | :s none";
            } else if (cmd.args.size() == 1 && (cmd.args[0] == "*" || cmd.args[0] == "none")) {
                // Pass through — expanded at execution time
            } else {
                std::vector<int> parsed;
                if (parse_selection_args(cmd.args, parsed, cmd.error)) {
                    cmd.args.clear();
                    cmd.args.reserve(parsed.size());
                    for (int idx : parsed) cmd.args.push_back(std::to_string(idx));
                }
            }
            break;

        // Commands with no argument constraints.
        case CmdType::SMILES:
        case CmdType::ADD_H:
        case CmdType::DEL_H:
        case CmdType::OPT:
        case CmdType::FRAG:
        case CmdType::HELP:
        case CmdType::NONE:
            break;
    }
}

Command parse_command(const std::string& input) {
    Command cmd;

    std::istringstream iss(input);
    std::string verb;
    if (!(iss >> verb)) {
        cmd.error = "Empty command";
        return cmd;
    }

    std::string tok;
    while (iss >> tok) cmd.args.push_back(tok);

    const CommandSpec* spec = find_command(verb);
    if (!spec) {
        cmd.error = "Unknown: " + verb + " - :help for commands";
        return cmd;
    }
    cmd.type = spec->type;
    validate_command(verb, cmd);
    return cmd;
}

}  // namespace xyzedit
