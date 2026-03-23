#include "core/commands.h"

#include <sstream>

namespace xyzedit {

static bool is_int(const std::string& s) {
    try { std::stoi(s); return true; }
    catch (...) { return false; }
}

static bool is_num(const std::string& s) {
    try { std::stod(s); return true; }
    catch (...) { return false; }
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

    } else if (verb == "p" || verb == "prev") {
        cmd.type = CmdType::PREV;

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
        if (cmd.args.size() != 2) cmd.error = "Usage: :b i j";
        else if (!is_int(cmd.args[0]) || !is_int(cmd.args[1])) cmd.error = "Indices must be integers";

    // --- Atoms ---
    } else if (verb == "del") {
        cmd.type = CmdType::DELETE;
        for (auto& x : cmd.args) if (!is_int(x)) { cmd.error = "Indices must be integers"; break; }

    } else if (verb == "c" || verb == "chg") {
        cmd.type = CmdType::CHANGE;
        if (cmd.args.empty()) cmd.error = "Usage: :c sym [i]";
        if (cmd.args.size() >= 2 && !is_int(cmd.args[1])) cmd.error = "Index must be integer";
        if (cmd.args.size() > 2) cmd.error = "Usage: :c sym [i]";

    } else if (verb == "ah" || verb == "addh") {
        cmd.type = CmdType::ADD_H;

    } else if (verb == "dh" || verb == "delh") {
        cmd.type = CmdType::DEL_H;

    } else if (verb == "add") {
        cmd.type = CmdType::ADD_ATOM;
        if (cmd.args.empty()) cmd.error = "Usage: :add sym [i]";
        if (cmd.args.size() >= 2 && !is_int(cmd.args[1])) cmd.error = "Index must be integer";
        if (cmd.args.size() > 2) cmd.error = "Usage: :add sym [i]";

    // --- Fragments ---
    } else if (verb == "smi") {
        cmd.type = CmdType::SMILES;
        if (cmd.args.empty()) cmd.error = "Usage: :smi <SMILES>";

    } else if (verb == "h" || verb == "hot") {
        cmd.type = CmdType::HOT;
        // :h = cycle expendable H, :h i = set hot atom
        if (cmd.args.size() == 1 && !is_int(cmd.args[0])) cmd.error = "Index must be integer";
        if (cmd.args.size() > 1) cmd.error = "Usage: :h [i]";

    } else if (verb == "m" || verb == "merge") {
        cmd.type = CmdType::MERGE;
        if (cmd.args.size() > 1) cmd.error = "Usage: :m [i]";
        else if (cmd.args.size() == 1 && !is_int(cmd.args[0])) cmd.error = "Index must be integer";

    // --- Selection ---
    } else if (verb == "inv" || verb == "invert") {
        cmd.type = CmdType::INVERT;
        if (cmd.args.size() > 1) cmd.error = "Usage: :inv [i]";
        if (cmd.args.size() == 1 && !is_int(cmd.args[0])) cmd.error = "Index must be integer";

    } else if (verb == "s" || verb == "sel") {
        cmd.type = CmdType::SELECT;
        if (cmd.args.empty()) cmd.error = "Usage: :s i [i...]";
        for (auto& x : cmd.args) if (!is_int(x)) { cmd.error = "Indices must be integers"; break; }

    // --- Other ---
    } else if (verb == "opt") {
        cmd.type = CmdType::OPT;

    } else if (verb == "f" || verb == "frag") {
        cmd.type = CmdType::FRAG;
        // args[0] = fragment name, "help", or "clear". No args = list/help.

    } else if (verb == "help") {
        cmd.type = CmdType::HELP;

    } else {
        cmd.error = "Unknown: " + verb + " - :help for commands";
    }

    return cmd;
}

}  // namespace xyzedit
