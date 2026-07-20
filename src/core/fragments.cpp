#include "core/fragments.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <stdexcept>

#include "core/constants.h"
#include "core/elements.h"
#include "core/math3d.h"
#include "core/xyz_io.h"

namespace fs = std::filesystem;

namespace xyzedit {

// Build rotation matrix that aligns vector 'from' to vector 'to'.
static Mat3 align_rotation(const Vec3& from, const Vec3& to) {
    Vec3 f = from.normalized();
    Vec3 t = to.normalized();
    Vec3 axis = f.cross(t);
    double sin_a = axis.length();
    double cos_a = f.dot(t);

    if (sin_a < 1e-8) {
        // Vectors are parallel or anti-parallel
        if (cos_a > 0) return Mat3::identity();
        // Anti-parallel: rotate 180 around any perpendicular axis
        Vec3 perp = (std::abs(f.x) < 0.9) ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
        Vec3 ax = f.cross(perp).normalized();
        return Mat3::rotation_axis(ax, M_PI);
    }

    double angle = std::atan2(sin_a, cos_a);
    return Mat3::rotation_axis(axis.normalized(), angle);
}

AddResult add_fragment(Molecule& main, const Molecule& fragment, const Vec3& position) {
    if (fragment.empty()) return {false, "No fragment loaded", 0, 0};

    double cx, cy, cz;
    fragment.centroid(cx, cy, cz);
    const int first = main.size();
    for (const auto& atom : fragment.atoms) {
        main.add_atom(atom.Z,
                      atom.x - cx + position.x,
                      atom.y - cy + position.y,
                      atom.z - cz + position.z);
    }
    for (int i = 0; i < fragment.size(); ++i)
        for (int neighbor : fragment.adj[i])
            if (neighbor > i) main.add_bond(first + i, first + neighbor);

    return {true, "", first, main.size() - 1};
}

MergeResult merge_fragment(Molecule& main, const Molecule& fragment,
                           int target_idx, int hot_idx, int expendable_h) {
    MergeResult result{false, "", 0, 0};

    if (target_idx < 0 || target_idx >= main.size()) {
        result.msg = "Invalid target atom index";
        return result;
    }
    if (hot_idx < 0 || hot_idx >= fragment.size()) {
        result.msg = "Invalid hot atom index";
        return result;
    }
    if (main.adj[target_idx].empty()) {
        result.msg = "Target atom has no bonds";
        return result;
    }

    // --- Step 1: Clobber terminal Hs on target ---
    // If target is a heavy atom, remove all its terminal hydrogens too.
    std::vector<int> to_remove;
    to_remove.push_back(target_idx);
    if (main.atoms[target_idx].Z != 1) {  // target is heavy
        for (int nb : main.adj[target_idx]) {
            if (main.atoms[nb].Z == 1 && main.adj[nb].size() == 1) {
                to_remove.push_back(nb);  // terminal H
            }
        }
    }

    // Save target's non-H neighbors (these bond to the hot atom)
    std::vector<int> target_neighbors;
    for (int nb : main.adj[target_idx]) {
        if (std::find(to_remove.begin(), to_remove.end(), nb) == to_remove.end()) {
            target_neighbors.push_back(nb);
        }
    }

    if (target_neighbors.empty() && main.adj[target_idx].size() > 0) {
        // All neighbors are being removed - use the first neighbor's neighbor instead
        // This handles edge cases but normally shouldn't happen
        result.msg = "No remaining neighbors after clobber";
        return result;
    }

    // Save target position and compute attach direction at the parent
    Vec3 target_pos{main.atoms[target_idx].x, main.atoms[target_idx].y,
                    main.atoms[target_idx].z};
    int parent_idx = target_neighbors[0];
    Vec3 parent_pos{main.atoms[parent_idx].x, main.atoms[parent_idx].y,
                    main.atoms[parent_idx].z};
    // Direction from parent toward where target was
    Vec3 attach_dir = (target_pos - parent_pos).normalized();

    // Remove target + its terminal Hs (descending order to preserve indices)
    std::sort(to_remove.rbegin(), to_remove.rend());
    for (int idx : to_remove) {
        main.remove_atom(idx);
    }

    // Adjust saved neighbor indices after removals
    for (int& nb : target_neighbors) {
        for (int removed : to_remove) {
            if (nb > removed) nb--;
        }
    }

    // --- Step 2: Orient fragment ---
    // Rotate fragment so the expendable H on hot atom points toward parent.
    // This preserves the fragment's internal angles (e.g. O at 109°, not 180°).
    Molecule frag = fragment;
    Vec3 hot_pos{frag.atoms[hot_idx].x, frag.atoms[hot_idx].y, frag.atoms[hot_idx].z};

    // Use the user-selected expendable atom for alignment (if valid terminal),
    // otherwise fall back to the first terminal H.
    int align_H = -1;
    if (expendable_h >= 0 && expendable_h < frag.size() &&
        frag.adj[expendable_h].size() == 1) {
        align_H = expendable_h;
    } else {
        for (int nb : frag.adj[hot_idx]) {
            if (frag.atoms[nb].Z == 1 && frag.adj[nb].size() == 1) {
                align_H = nb;
                break;
            }
        }
    }

    // Determine the fragment direction to align toward the parent.
    Vec3 frag_dir{0, 0, 0};
    if (align_H >= 0) {
        // Use the expendable H direction
        frag_dir = {frag.atoms[align_H].x - hot_pos.x,
                    frag.atoms[align_H].y - hot_pos.y,
                    frag.atoms[align_H].z - hot_pos.z};
    } else {
        // No expendable H (e.g. N in pyridine/quinoline).
        // Find the direction with most open space: negate the average
        // of all neighbor bond vectors from the hot atom.
        Vec3 avg_nb{0, 0, 0};
        for (int nb : frag.adj[hot_idx]) {
            Vec3 d{frag.atoms[nb].x - hot_pos.x,
                   frag.atoms[nb].y - hot_pos.y,
                   frag.atoms[nb].z - hot_pos.z};
            double len = d.length();
            if (len > 1e-8) {
                avg_nb.x += d.x / len;
                avg_nb.y += d.y / len;
                avg_nb.z += d.z / len;
            }
        }
        // Point away from neighbors = most open space
        frag_dir = avg_nb * -1.0;
    }
    frag_dir = frag_dir.normalized();

    // Rotate fragment so frag_dir aligns toward the parent
    Vec3 desired = attach_dir * -1.0;
    if (frag_dir.length_sq() > 1e-8 && desired.length_sq() > 1e-8) {
        Mat3 rot = align_rotation(frag_dir, desired);
        for (int i = 0; i < frag.size(); ++i) {
            Vec3 p{frag.atoms[i].x - hot_pos.x, frag.atoms[i].y - hot_pos.y,
                   frag.atoms[i].z - hot_pos.z};
            Vec3 rp = rot * p;
            frag.atoms[i].x = rp.x + hot_pos.x;
            frag.atoms[i].y = rp.y + hot_pos.y;
            frag.atoms[i].z = rp.z + hot_pos.z;
        }
    }

    // --- Step 3: Position fragment at correct bond length from parent ---
    // First translate so hot atom is at target position
    hot_pos = {frag.atoms[hot_idx].x, frag.atoms[hot_idx].y, frag.atoms[hot_idx].z};
    Vec3 translation = target_pos - hot_pos;

    // Then adjust along parent→hot direction to correct bond length
    Vec3 pp{main.atoms[target_neighbors[0]].x, main.atoms[target_neighbors[0]].y,
            main.atoms[target_neighbors[0]].z};
    Vec3 hot_placed = target_pos;
    Vec3 bond_dir = (hot_placed - pp).normalized();
    double desired_bl = bond_threshold(main.atoms[target_neighbors[0]].Z,
                                       frag.atoms[hot_idx].Z) * constants::kBondLengthScale;
    desired_bl = std::clamp(desired_bl, constants::kBondLengthMin, constants::kBondLengthMax);
    Vec3 correct_pos = pp + bond_dir * desired_bl;
    translation = translation + (correct_pos - hot_placed);

    // Append entire fragment
    int first_new = main.size();
    for (int i = 0; i < frag.size(); ++i) {
        auto& a = frag.atoms[i];
        main.add_atom(a.Z, a.x + translation.x, a.y + translation.y,
                      a.z + translation.z);
    }
    result.new_bond_start = first_new;
    result.new_bond_end = first_new + frag.size() - 1;
    // Copy fragment internal bonds
    for (int i = 0; i < frag.size(); ++i) {
        for (int j : frag.adj[i]) {
            if (j > i) {
                main.add_bond(first_new + i, first_new + j);
            }
        }
    }

    // Bond hot atom to target's former neighbors
    int hot_in_main = first_new + hot_idx;
    for (int nb : target_neighbors) {
        main.add_bond(hot_in_main, nb);
    }

    // --- Step 4: Remove expendable atom from hot atom ---
    // If user specified expendable_h, use that (mapped to new index).
    // Otherwise pick the H closest to parent.
    int h_to_remove = -1;
    if (expendable_h >= 0) {
        // Map fragment-local expendable_h index to main mol index
        h_to_remove = first_new + expendable_h;
        // Verify it's a valid terminal atom bonded to hot atom
        if (h_to_remove >= main.size() ||
            main.adj[h_to_remove].size() != 1 ||
            !main.has_bond(hot_in_main, h_to_remove)) {
            h_to_remove = -1;  // fall back to auto
        }
    }
    if (h_to_remove < 0) {
        // Auto: pick H closest to parent
        int parent_after_append = target_neighbors[0];
        Vec3 parent_p{main.atoms[parent_after_append].x, main.atoms[parent_after_append].y,
                      main.atoms[parent_after_append].z};
        double closest_dist = 1e30;
        for (int nb : main.adj[hot_in_main]) {
            if (main.atoms[nb].Z == 1 && main.adj[nb].size() == 1) {
                Vec3 hp{main.atoms[nb].x, main.atoms[nb].y, main.atoms[nb].z};
                double d = (hp - parent_p).length();
                if (d < closest_dist) {
                    closest_dist = d;
                    h_to_remove = nb;
                }
            }
        }
    }
    if (h_to_remove >= 0) {
        main.remove_atom(h_to_remove);
        if (h_to_remove >= result.new_bond_start &&
            h_to_remove <= result.new_bond_end) result.new_bond_end--;
    }

    main.modified = true;
    result.ok = true;
    // new_bond range may have been adjusted by trimming
    if (result.new_bond_end >= main.size()) result.new_bond_end = main.size() - 1;
    return result;
}

Molecule load_fragment(const std::string& path) {
    return read_xyz(path);
}

std::vector<std::string> list_fragments(const std::string& fragments_dir) {
    std::vector<std::string> names;
    if (!fs::exists(fragments_dir)) return names;

    for (const auto& entry : fs::directory_iterator(fragments_dir)) {
        if (entry.path().extension() == ".xyz") {
            names.push_back(entry.path().stem().string());
        }
    }
    std::sort(names.begin(), names.end());
    return names;
}

}  // namespace xyzedit
