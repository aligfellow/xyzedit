#include "core/hydrogens.h"

#include <algorithm>
#include <cmath>
#include <numeric>

#include "core/math3d.h"

namespace xyzedit {

static double h_bond_length(int Z) {
    switch (Z) {
        case 6:  return 1.09;
        case 7:  return 1.01;
        case 8:  return 0.96;
        case 14: return 1.48;
        case 15: return 1.42;
        case 16: return 1.34;
        default: return 1.09;
    }
}

static Vec3 any_perp(const Vec3& v) {
    Vec3 u = v.normalized();
    Vec3 ref = (std::abs(u.x) < 0.9) ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
    return u.cross(ref).normalized();
}

// Generate n evenly-distributed unit vectors on a sphere.
// Uses exact polyhedra for n <= 6 (chemically standard geometries),
// Fibonacci spiral for n > 6 (works for any coordination number).
static std::vector<Vec3> ideal_geometry(int n) {
    if (n <= 0) return {};
    if (n == 1) return {{1, 0, 0}};
    if (n == 2) return {{0, 0, 1}, {0, 0, -1}};

    if (n == 3) {  // trigonal planar
        return {{1, 0, 0},
                {-0.5, std::sqrt(3.0) / 2.0, 0},
                {-0.5, -std::sqrt(3.0) / 2.0, 0}};
    }
    if (n == 4) {  // tetrahedral
        double c = 1.0 / std::sqrt(3.0);
        return {{c, c, c}, {c, -c, -c}, {-c, c, -c}, {-c, -c, c}};
    }
    if (n == 5) {  // trigonal bipyramidal
        return {{0, 0, 1}, {0, 0, -1},
                {1, 0, 0},
                {-0.5, std::sqrt(3.0) / 2.0, 0},
                {-0.5, -std::sqrt(3.0) / 2.0, 0}};
    }
    if (n == 6) {  // octahedral
        return {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    }

    // n > 6: Fibonacci sphere - gives near-optimal distribution for any n
    std::vector<Vec3> dirs(n);
    double golden = (1.0 + std::sqrt(5.0)) / 2.0;
    for (int i = 0; i < n; ++i) {
        double theta = std::acos(1.0 - 2.0 * (i + 0.5) / n);
        double phi = 2.0 * M_PI * i / golden;
        dirs[i] = {std::sin(theta) * std::cos(phi),
                   std::sin(theta) * std::sin(phi),
                   std::cos(theta)};
    }
    return dirs;
}

// Rotate ideal polyhedron to best align with the fixed bond directions.
// Uses Kabsch-like approach: align first fixed bond, then rotate around it
// to minimize total angular error to remaining fixed bonds.
static std::vector<Vec3> align_ideal_to_fixed(std::vector<Vec3> ideal,
                                               const std::vector<Vec3>& fixed) {
    if (fixed.empty() || ideal.empty()) return ideal;

    // Step 1: find the ideal vertex closest to the first fixed bond
    Vec3 f0 = fixed[0].normalized();
    int best_idx = 0;
    double best_dot = -2;
    for (int i = 0; i < static_cast<int>(ideal.size()); ++i) {
        double d = ideal[i].dot(f0);
        if (d > best_dot) { best_dot = d; best_idx = i; }
    }

    // Rotate entire polyhedron to align ideal[best_idx] with f0
    Vec3 from = ideal[best_idx].normalized();
    Vec3 axis = from.cross(f0);
    double sin_a = axis.length();
    double cos_a = from.dot(f0);

    Mat3 rot = Mat3::identity();
    if (sin_a > 1e-8) {
        double angle = std::atan2(sin_a, cos_a);
        rot = Mat3::rotation_axis(axis.normalized(), angle);
    } else if (cos_a < 0) {
        Vec3 perp = any_perp(from);
        rot = Mat3::rotation_axis(perp, M_PI);
    }
    for (auto& v : ideal) v = rot * v;

    // Step 2: if we have more fixed bonds, rotate around f0 to best align
    if (fixed.size() >= 2) {
        // Try 72 rotations around f0, pick the one that minimizes total error
        double best_score = -1e30;
        Mat3 best_rot = Mat3::identity();
        for (int step = 0; step < 72; ++step) {
            double phi = 2.0 * M_PI * step / 72.0;
            Mat3 trial = Mat3::rotation_axis(f0, phi);

            double score = 0;
            for (size_t fi = 1; fi < fixed.size(); ++fi) {
                Vec3 fdir = fixed[fi].normalized();
                double max_dot = -2;
                for (auto& id : ideal) {
                    double d = (trial * id).dot(fdir);
                    if (d > max_dot) max_dot = d;
                }
                score += max_dot;
            }
            if (score > best_score) {
                best_score = score;
                best_rot = trial;
            }
        }
        for (auto& v : ideal) v = best_rot * v;
    }

    return ideal;
}

// Greedy assignment: match fixed bonds to nearest ideal vertices.
// Returns indices of ideal vertices assigned to fixed bonds.
static std::vector<int> assign_fixed(const std::vector<Vec3>& ideal,
                                      const std::vector<Vec3>& fixed) {
    std::vector<int> assigned;
    std::vector<bool> used(ideal.size(), false);

    for (auto& f : fixed) {
        Vec3 fn = f.normalized();
        int best = -1;
        double best_dot = -2;
        for (int i = 0; i < static_cast<int>(ideal.size()); ++i) {
            if (used[i]) continue;
            double d = ideal[i].dot(fn);
            if (d > best_dot) { best_dot = d; best = i; }
        }
        if (best >= 0) {
            assigned.push_back(best);
            used[best] = true;
        }
    }
    return assigned;
}

int add_hydrogens_geom(Molecule& mol, const std::vector<int>& atom_indices, int count) {
    int total_added = 0;

    for (int idx : atom_indices) {
        if (idx < 0 || idx >= mol.size()) continue;
        // Allow adding H to any atom, including H itself (H-H bonds)

        Vec3 center{mol.atoms[idx].x, mol.atoms[idx].y, mol.atoms[idx].z};

        // Separate neighbors into fixed (heavy) and movable (terminal H)
        std::vector<Vec3> fixed_dirs;
        std::vector<int> existing_H;

        for (int nb : mol.adj[idx]) {
            Vec3 dir{mol.atoms[nb].x - center.x, mol.atoms[nb].y - center.y,
                     mol.atoms[nb].z - center.z};
            if (mol.atoms[nb].Z == 1 && mol.adj[nb].size() == 1) {
                existing_H.push_back(nb);
            } else {
                fixed_dirs.push_back(dir);
            }
        }

        int n_fixed = static_cast<int>(fixed_dirs.size());
        int n_existing_H = static_cast<int>(existing_H.size());

        // Determine total H after operation
        // Default (count=0): add exactly 1 H. User clicks again for more.
        // count>0: add exactly that many.
        int total_H;
        if (count > 0) {
            total_H = n_existing_H + count;
        } else {
            total_H = n_existing_H + 1;
        }
        if (total_H <= 0) total_H = 1;

        int total_coord = n_fixed + total_H;

        // Generate ideal polyhedron for the total coordination
        auto ideal = ideal_geometry(total_coord);

        // Align polyhedron to best match the fixed bond directions
        ideal = align_ideal_to_fixed(ideal, fixed_dirs);

        // Assign fixed bonds to nearest ideal vertices
        auto assigned = assign_fixed(ideal, fixed_dirs);

        // Collect unassigned ideal vertices - these are H positions
        std::vector<bool> is_assigned(ideal.size(), false);
        for (int a : assigned) is_assigned[a] = true;

        std::vector<Vec3> h_dirs;
        for (int i = 0; i < static_cast<int>(ideal.size()); ++i) {
            if (!is_assigned[i]) h_dirs.push_back(ideal[i]);
        }

        double bl = h_bond_length(mol.atoms[idx].Z);

        // Reposition existing terminal H
        int h_pos_idx = 0;
        for (int hi : existing_H) {
            if (h_pos_idx < static_cast<int>(h_dirs.size())) {
                Vec3 pos = h_dirs[h_pos_idx].normalized() * bl;
                mol.atoms[hi].x = center.x + pos.x;
                mol.atoms[hi].y = center.y + pos.y;
                mol.atoms[hi].z = center.z + pos.z;
                h_pos_idx++;
            }
        }

        // Add new H at remaining positions
        int newly_added = 0;
        while (h_pos_idx < static_cast<int>(h_dirs.size())) {
            Vec3 pos = h_dirs[h_pos_idx].normalized() * bl;
            int hi = mol.add_atom(1, center.x + pos.x, center.y + pos.y,
                                  center.z + pos.z);
            mol.add_bond(idx, hi);
            newly_added++;
            h_pos_idx++;
        }

        total_added += newly_added;
    }

    mol.modified = true;
    return total_added;
}

void redistribute_hydrogens(Molecule& mol, const std::vector<int>& atom_indices) {
    for (int idx : atom_indices) {
        if (idx < 0 || idx >= mol.size()) continue;
        // Allow adding H to any atom, including H itself (H-H bonds)

        Vec3 center{mol.atoms[idx].x, mol.atoms[idx].y, mol.atoms[idx].z};

        std::vector<Vec3> fixed_dirs;
        std::vector<int> existing_H;

        for (int nb : mol.adj[idx]) {
            Vec3 dir{mol.atoms[nb].x - center.x, mol.atoms[nb].y - center.y,
                     mol.atoms[nb].z - center.z};
            if (mol.atoms[nb].Z == 1 && mol.adj[nb].size() == 1) {
                existing_H.push_back(nb);
            } else {
                fixed_dirs.push_back(dir);
            }
        }

        if (existing_H.empty()) continue;

        int total_coord = static_cast<int>(fixed_dirs.size()) + static_cast<int>(existing_H.size());
        auto ideal = ideal_geometry(total_coord);
        ideal = align_ideal_to_fixed(ideal, fixed_dirs);
        auto assigned = assign_fixed(ideal, fixed_dirs);

        std::vector<bool> is_assigned(ideal.size(), false);
        for (int a : assigned) is_assigned[a] = true;

        double bl = h_bond_length(mol.atoms[idx].Z);
        int h_pos_idx = 0;
        for (int hi : existing_H) {
            // Find next unassigned ideal direction
            while (h_pos_idx < static_cast<int>(ideal.size()) && is_assigned[h_pos_idx])
                h_pos_idx++;
            if (h_pos_idx < static_cast<int>(ideal.size())) {
                Vec3 pos = ideal[h_pos_idx].normalized() * bl;
                mol.atoms[hi].x = center.x + pos.x;
                mol.atoms[hi].y = center.y + pos.y;
                mol.atoms[hi].z = center.z + pos.z;
                h_pos_idx++;
            }
        }
    }
    mol.modified = true;
}

}  // namespace xyzedit
