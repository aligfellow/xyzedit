#include "core/history.h"

namespace xyzedit {

void History::push(const Molecule& mol) {
    undo_.push_back(mol);
    if (static_cast<int>(undo_.size()) > MAX_HISTORY) {
        undo_.erase(undo_.begin());
    }
    redo_.clear();  // new edit invalidates redo stack
}

bool History::undo(Molecule& mol) {
    if (undo_.empty()) return false;
    redo_.push_back(mol);         // save current for redo
    mol = undo_.back();           // restore previous
    undo_.pop_back();
    return true;
}

bool History::redo(Molecule& mol) {
    if (redo_.empty()) return false;
    undo_.push_back(mol);         // save current for undo
    mol = redo_.back();           // restore next
    redo_.pop_back();
    return true;
}

void History::clear() {
    undo_.clear();
    redo_.clear();
}

}  // namespace xyzedit
