#pragma once

#include <string>
#include <vector>

namespace xyzedit {

enum class CmdType {
    NONE,
    QUIT,          // :q
    WRITE,         // :w [filename]
    EDIT,          // :e filename
    DIST,          // :d i j [value]
    ANGLE,         // :a i j k [value]
    TORSION,       // :t i j k l [value]
    SMILES,        // :smi SMILES_STRING
    ADD_ATOM,      // :atom sym [i]
    ADD_H,         // :ah - add H to selected
    DEL_H,         // :dh - remove H from selected
    DELETE,        // :del [idx...]
    BOND,          // :b i j
    CHANGE,        // :swap sym [i] - swap element in place
    HOT,           // :h i - set hot atom
    HOT_DEL,       // :hh - cycle expendable to heavy terminal neighbor
    MERGE,         // :m i - merge at atom
    ADD_FRAGMENT,  // :add [x y z] - place fragment without bonding
    INVERT,        // :inv [i] - invert stereocenter
    MIRROR,        // :mir - mirror the whole molecule (enantiomer)
    SELECT,        // :s i [i...], :s 1-5, :s 1,3,8
    NEXT,          // :n
    PREV,          // :p
    JUMP,          // :j N - jump to absolute frame N (1-based)
    OPT,           // :opt/:o [all] [gfnff|gfn2|gxtb] [n=N] [c=N] [m=N]
    FRAG,          // :f [name|help|clear]
    REDETECT,      // :bonds - rebuild bonds from geometry (VDW thresholds)
    HELP,          // :help
    READ,          // :r/:read - toggle read mode (trajectory viewer)
    SIDEBAR,       // :sb - toggle sidebar visibility
    PLAY,          // :play [fps] - play frames (Space in read mode)
};

struct Command {
    CmdType type = CmdType::NONE;
    std::vector<std::string> args;
    std::string error;
};

Command parse_command(const std::string& input);

// --- Command registry ---------------------------------------------------------
// Single source of truth for command verbs, usage, and one-line help. The parser
// maps a verb to a CmdType through this table, and the help strings are generated
// from it, so the two can no longer drift apart.
struct CommandSpec {
    CmdType type;
    std::vector<std::string> verbs;  // verbs[0] is the canonical form; the rest are aliases
    std::string usage;               // e.g. ":d i j [value]"
    std::string help;                // one-line description
    std::string group;               // sidebar help section: "Geometry" | "Edit" | "Fragment" | "File"
};

const std::vector<CommandSpec>& command_specs();

// Exact-match lookup of a verb to its spec, or nullptr if unknown.
const CommandSpec* find_command(const std::string& verb);

// Compact ":verb :verb ..." list of every command (for the :help status line).
std::string command_summary();

// Aligned "usage  help" block, one command per line (for the CLI -h output).
std::string command_help_block();

}  // namespace xyzedit
