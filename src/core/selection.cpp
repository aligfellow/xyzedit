#include "core/selection.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace xyzedit {

std::vector<int> pick_atoms_in_screen_rect(const Molecule& mol,
                                           const Mat3& rotation,
                                           double zoom,
                                           double center_x,
                                           double center_y,
                                           double center_z,
                                           double screen_cx,
                                           double screen_cy,
                                           int x0,
                                           int y0,
                                           int x1,
                                           int y1) {
    std::vector<int> picked;
    if (mol.empty()) return picked;

    const double min_x = static_cast<double>(std::min(x0, x1));
    const double max_x = static_cast<double>(std::max(x0, x1));
    const double min_y = static_cast<double>(std::min(y0, y1));
    const double max_y = static_cast<double>(std::max(y0, y1));

    picked.reserve(static_cast<size_t>(mol.size()));
    for (int i = 0; i < mol.size(); ++i) {
        const auto& atom = mol.atoms[i];
        Vec3 p{atom.x - center_x, atom.y - center_y, atom.z - center_z};
        Vec3 rp = rotation * p;
        const double sx = screen_cx + rp.x * zoom;
        const double sy = screen_cy - rp.y * zoom;

        if (sx >= min_x && sx <= max_x && sy >= min_y && sy <= max_y) {
            picked.push_back(i);
        }
    }
    return picked;
}

std::string format_selection_compact(const Molecule& mol,
                                     const std::vector<int>& selection,
                                     std::size_t min_range_len) {
    if (selection.empty() || mol.empty()) return {};

    std::vector<int> idxs;
    idxs.reserve(selection.size());
    std::vector<uint8_t> seen(static_cast<std::size_t>(mol.size()), 0);
    for (int idx : selection) {
        if (idx < 0 || idx >= mol.size()) continue;
        const std::size_t uidx = static_cast<std::size_t>(idx);
        if (seen[uidx]) continue;
        seen[uidx] = 1;
        idxs.push_back(idx);
    }
    if (idxs.empty()) return {};

    std::string out;
    bool first_token = true;
    auto append_token = [&](const std::string& token) {
        if (!first_token) out += ",";
        out += token;
        first_token = false;
    };

    std::size_t i = 0;
    while (i < idxs.size()) {
        std::size_t j = i + 1;
        while (j < idxs.size() && idxs[j] == idxs[j - 1] + 1) ++j;

        const std::size_t run_len = j - i;
        if (run_len >= min_range_len) {
            append_token(std::to_string(idxs[i]) + "-" + std::to_string(idxs[j - 1]));
        } else {
            for (std::size_t k = i; k < j; ++k) {
                const int idx = idxs[k];
                append_token(mol.atoms[idx].symbol + std::to_string(idx));
            }
        }
        i = j;
    }

    return out;
}

std::vector<int> grow_selection(const Molecule& mol,
                                const std::vector<int>& selection,
                                int layers) {
    if (selection.empty() || mol.empty()) return selection;
    const int n = mol.size();

    std::vector<uint8_t> in_sel(static_cast<size_t>(n), 0);
    for (int idx : selection) {
        if (idx >= 0 && idx < n) in_sel[static_cast<size_t>(idx)] = 1;
    }

    if (layers > 0) {
        for (int step = 0; step < layers; ++step) {
            std::vector<int> to_add;
            for (int i = 0; i < n; ++i) {
                if (!in_sel[i]) continue;
                for (int nb : mol.adj[i]) {
                    if (nb >= 0 && nb < n && !in_sel[nb]) {
                        to_add.push_back(nb);
                    }
                }
            }
            for (int idx : to_add) in_sel[static_cast<size_t>(idx)] = 1;
        }
    } else {
        const int shrink_steps = -layers;
        for (int step = 0; step < shrink_steps; ++step) {
            std::vector<uint8_t> keep = in_sel;
            for (int i = 0; i < n; ++i) {
                if (!in_sel[i]) continue;
                for (int nb : mol.adj[i]) {
                    if (nb >= 0 && nb < n && !in_sel[nb]) {
                        keep[i] = 0;
                        break;
                    }
                }
            }
            // If shrink would clear everything, keep the original
            bool any = false;
            for (int i = 0; i < n && !any; ++i) any = keep[i];
            if (!any) break;
            in_sel = keep;
        }
    }

    std::vector<int> result;
    for (int i = 0; i < n; ++i) {
        if (in_sel[i]) result.push_back(i);
    }
    return result;
}

std::vector<int> prune_selection(const Molecule& mol, const std::vector<int>& selection) {
    std::vector<int> kept;
    kept.reserve(selection.size());
    for (int i : selection)
        if (i >= 0 && i < mol.size()) kept.push_back(i);
    return kept;
}

}  // namespace xyzedit
