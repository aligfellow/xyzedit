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
    INVERT,        // :inv [i] - invert stereocenter
    SELECT,        // :s i [i...], :s 1-5, :s 1,3,8
    NEXT,          // :n
    PREV,          // :p
    JUMP,          // :j N - jump to absolute frame N (1-based)
    OPT,           // :opt/:o [all] [gfn2] [c=N] [m=N]
    FRAG,          // :f [name|help|clear]
    REDETECT,      // :bonds - rebuild bonds from geometry (VDW thresholds)
    HELP,          // :help
};

struct Command {
    CmdType type = CmdType::NONE;
    std::vector<std::string> args;
    std::string error;
};

Command parse_command(const std::string& input);

}  // namespace xyzedit
