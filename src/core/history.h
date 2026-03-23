#pragma once

#include <vector>

#include "core/molecule.h"

namespace xyzedit {

class History {
public:
    // Save current state before an edit
    void push(const Molecule& mol);

    // Undo: restore previous state. Returns false if nothing to undo.
    bool undo(Molecule& mol);

    // Redo: restore next state. Returns false if nothing to redo.
    bool redo(Molecule& mol);

    bool can_undo() const { return !undo_.empty(); }
    bool can_redo() const { return !redo_.empty(); }

    void clear();

private:
    std::vector<Molecule> undo_;
    std::vector<Molecule> redo_;
    static constexpr int MAX_HISTORY = 100;
};

}  // namespace xyzedit
