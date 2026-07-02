#include "core/commands.h"

#include <set>
#include <sstream>

#include "core/string_utils.h"

namespace xyzedit {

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

    // --- File / session ---
    if (verb == "q" || verb == "quit" || verb == "q!" || verb == "wq") {
        cmd.type = CmdType::QUIT;
        // q! = force, wq = save+quit - pass through as args
        if (verb == "q!") cmd.args.push_back("!");
        else if (verb == "wq") cmd.args.push_back("wq");

    } else if (verb == "w" || verb == "write") {
        cmd.type = CmdType::WRITE;
        if (cmd.args.size() > 1) cmd.error = "Usage: :w [filename]";

    } else if (verb == "e" || verb == "edit") {
        cmd.type = CmdType::EDIT;
        if (cmd.args.size() != 1) cmd.error = "Usage: :e <filename>";

    } else if (verb == "n" || verb == "next") {
        cmd.type = CmdType::NEXT;
        if (cmd.args.size() > 1) cmd.error = "Usage: :n [N]";
        else if (cmd.args.size() == 1) {
            int step;
            if (!parse_int_strict(cmd.args[0], step) || step <= 0)
                cmd.error = "Usage: :n [N] (N must be a positive integer)";
        }

    } else if (verb == "p" || verb == "prev" || verb == "N" || verb == "Next" || verb == "previous") {
        cmd.type = CmdType::PREV;
        if (cmd.args.size() > 1) cmd.error = "Usage: :p [N]";
        else if (cmd.args.size() == 1) {
            int step;
            if (!parse_int_strict(cmd.args[0], step) || step <= 0)
                cmd.error = "Usage: :p [N] (N must be a positive integer)";
        }

    } else if (verb == "j" || verb == "jump") {
        cmd.type = CmdType::JUMP;
        int n;
        if (cmd.args.size() != 1 || !parse_int_strict(cmd.args[0], n) || n <= 0)
            cmd.error = "Usage: :j N (jump to frame N, N >= 1)";

    // --- Geometry ---
    } else if (verb == "d" || verb == "dist") {
        cmd.type = CmdType::DIST;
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

    } else if (verb == "a" || verb == "ang") {
        cmd.type = CmdType::ANGLE;
        if (cmd.args.size() == 3) {
            for (auto& x : cmd.args) if (!is_int(x)) { cmd.error = "Indices must be integers"; break; }
        } else if (cmd.args.size() == 4) {
            for (int i = 0; i < 3; ++i) if (!is_int(cmd.args[i])) { cmd.error = "Indices must be integers"; break; }
            if (cmd.error.empty() && !is_num(cmd.args[3])) cmd.error = "Angle must be a number";
        } else {
            cmd.error = "Usage: :a i j k [value]";
        }

    } else if (verb == "t" || verb == "tor") {
        cmd.type = CmdType::TORSION;
        if (cmd.args.size() == 4) {
            for (auto& x : cmd.args) if (!is_int(x)) { cmd.error = "Indices must be integers"; break; }
        } else if (cmd.args.size() == 5) {
            for (int i = 0; i < 4; ++i) if (!is_int(cmd.args[i])) { cmd.error = "Indices must be integers"; break; }
            if (cmd.error.empty() && !is_num(cmd.args[4])) cmd.error = "Torsion must be a number";
        } else {
            cmd.error = "Usage: :t i j k l [value]";
        }

    // --- Bonds ---
    } else if (verb == "b" || verb == "bond") {
        cmd.type = CmdType::BOND;
        if (cmd.args.size() == 2) {
            if (!is_int(cmd.args[0]) || !is_int(cmd.args[1])) cmd.error = "Indices must be integers";
        } else if (cmd.args.size() != 0) {
            cmd.error = "Usage: :b [i j]";
        }

    // --- Atoms ---
    } else if (verb == "del") {
        cmd.type = CmdType::DELETE;
        if (!(cmd.args.size() == 1 && cmd.args[0] == "*")) {
            for (auto& x : cmd.args) if (!is_int(x)) { cmd.error = "Indices must be integers"; break; }
        }

    } else if (verb == "swap") {
        cmd.type = CmdType::CHANGE;
        if (cmd.args.empty()) cmd.error = "Usage: :swap sym [i]";
        if (cmd.args.size() >= 2 && !is_int(cmd.args[1])) cmd.error = "Index must be integer";
        if (cmd.args.size() > 2) cmd.error = "Usage: :swap sym [i]";

    } else if (verb == "ah" || verb == "addh") {
        cmd.type = CmdType::ADD_H;

    } else if (verb == "dh" || verb == "delh") {
        cmd.type = CmdType::DEL_H;

    } else if (verb == "atom") {
        cmd.type = CmdType::ADD_ATOM;
        if (cmd.args.empty()) cmd.error = "Usage: :atom sym [i]";
        if (cmd.args.size() >= 2 && !is_int(cmd.args[1])) cmd.error = "Index must be integer";
        if (cmd.args.size() > 2) cmd.error = "Usage: :atom sym [i]";

    // --- Fragments ---
    } else if (verb == "smi") {
        cmd.type = CmdType::SMILES;
        // No args = output current mol as SMILES; with args = load fragment from SMILES

    } else if (verb == "h" || verb == "hot") {
        cmd.type = CmdType::HOT;
        // :h = cycle expendable H, :h i = set hot atom
        if (cmd.args.size() == 1 && !is_int(cmd.args[0])) cmd.error = "Index must be integer";
        if (cmd.args.size() > 1) cmd.error = "Usage: :h [i]";

    } else if (verb == "hh") {
        cmd.type = CmdType::HOT_DEL;
        // :hh = cycle heavy terminal, :hh i = set hot atom + pick heavy terminal
        if (cmd.args.size() == 1 && !is_int(cmd.args[0])) cmd.error = "Index must be integer";
        if (cmd.args.size() > 1) cmd.error = "Usage: :hh [i]";

    } else if (verb == "m" || verb == "merge") {
        cmd.type = CmdType::MERGE;
        if (cmd.args.size() > 1) cmd.error = "Usage: :m [i]";
        else if (cmd.args.size() == 1 && !is_int(cmd.args[0])) cmd.error = "Index must be integer";

    // --- Selection ---
    } else if (verb == "inv" || verb == "invert") {
        cmd.type = CmdType::INVERT;
        if (cmd.args.size() == 2 || cmd.args.size() > 3) {
            cmd.error = "Usage: :inv [center [idx1 idx2]]";
        } else {
            for (auto& x : cmd.args) if (!is_int(x)) { cmd.error = "Indices must be integers"; break; }
        }

    } else if (verb == "s" || verb == "sel") {
        cmd.type = CmdType::SELECT;
        if (cmd.args.empty()) {
            cmd.error = "Usage: :s i [i...] | :s 1-5 | :s * | :s none";
        } else if (cmd.args.size() == 1 && (cmd.args[0] == "*" || cmd.args[0] == "none")) {
            // Pass through — expanded at execution time
        } else {
            std::vector<int> parsed;
            if (!parse_selection_args(cmd.args, parsed, cmd.error)) {
                // cmd.error set by parser
            } else {
                cmd.args.clear();
                cmd.args.reserve(parsed.size());
                for (int idx : parsed) cmd.args.push_back(std::to_string(idx));
            }
        }

    // --- Other ---
    } else if (verb == "opt" || verb == "o") {
        cmd.type = CmdType::OPT;

    } else if (verb == "f" || verb == "frag") {
        cmd.type = CmdType::FRAG;
        // args[0] = fragment name, "help", or "clear". No args = list/help.

    } else if (verb == "bonds" || verb == "redetect") {
        cmd.type = CmdType::REDETECT;
        if (!cmd.args.empty()) cmd.error = "Usage: :bonds";

    } else if (verb == "help") {
        cmd.type = CmdType::HELP;

    } else {
        cmd.error = "Unknown: " + verb + " - :help for commands";
    }

    return cmd;
}

}  // namespace xyzedit
