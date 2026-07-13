#include "core/molecule.h"

#include <algorithm>
#include <cmath>
#include <queue>
#include <set>

#include "core/elements.h"
#include "core/math3d.h"

namespace xyzedit {

int Molecule::add_atom(int Z, double x, double y, double z) {
    atoms.push_back({Z, x, y, z, element_symbol(Z)});
    adj.emplace_back();
    modified = true;
    return static_cast<int>(atoms.size()) - 1;
}

void Molecule::remove_atom(int idx) {
    if (idx < 0 || idx >= size()) return;

    // Remove all bonds involving this atom
    for (int neighbor : adj[idx]) {
        auto& nbr = adj[neighbor];
        nbr.erase(std::remove(nbr.begin(), nbr.end(), idx), nbr.end());
    }

    atoms.erase(atoms.begin() + idx);
    adj.erase(adj.begin() + idx);

    // Renumber: decrement indices > idx in all adjacency lists
    for (auto& neighbors : adj) {
        for (int& n : neighbors) {
            if (n > idx) --n;
        }
    }
    modified = true;
}

void Molecule::add_bond(int i, int j) {
    if (i < 0 || j < 0 || i >= size() || j >= size() || i == j) return;
    if (has_bond(i, j)) return;
    adj[i].push_back(j);
    adj[j].push_back(i);
    modified = true;
}

void Molecule::remove_bond(int i, int j) {
    if (i < 0 || j < 0 || i >= size() || j >= size()) return;
    auto& ai = adj[i];
    ai.erase(std::remove(ai.begin(), ai.end(), j), ai.end());
    auto& aj = adj[j];
    aj.erase(std::remove(aj.begin(), aj.end(), i), aj.end());
    modified = true;
}

bool Molecule::has_bond(int i, int j) const {
    if (i < 0 || j < 0 || i >= size() || j >= size()) return false;
    return std::find(adj[i].begin(), adj[i].end(), j) != adj[i].end();
}

// Compute angle at center between atoms a and b (degrees).
static double angle_at(const std::vector<Atom>& atoms, int a, int center, int b) {
    Vec3 va{atoms[a].x - atoms[center].x, atoms[a].y - atoms[center].y,
            atoms[a].z - atoms[center].z};
    Vec3 vb{atoms[b].x - atoms[center].x, atoms[b].y - atoms[center].y,
            atoms[b].z - atoms[center].z};
    double la = va.length(), lb = vb.length();
    if (la < 1e-12 || lb < 1e-12) return 180.0;
    double cosang = va.dot(vb) / (la * lb);
    return std::acos(std::clamp(cosang, -1.0, 1.0)) * 180.0 / M_PI;
}

void Molecule::detect_bonds() {
    // Clear existing bonds
    for (auto& neighbors : adj) neighbors.clear();

    // Phase 1: distance-based candidates
    // Collect as (confidence, i, j) sorted by confidence descending so
    // strongest bonds are added first for the geometry check phase.
    struct BondCandidate {
        double confidence;
        int i, j;
        double dist;
    };
    std::vector<BondCandidate> candidates;

    for (int i = 0; i < size(); ++i) {
        for (int j = i + 1; j < size(); ++j) {
            double d = distance(i, j);
            double thresh = bond_threshold(atoms[i].Z, atoms[j].Z);
            if (d < thresh && d > 0.4) {
                double conf = 1.0 - d / thresh;
                candidates.push_back({conf, i, j, d});
            }
        }
    }

    // Sort strongest bonds first - high-confidence bonds are added without
    // geometric checks; weaker bonds are validated against existing geometry.
    std::sort(candidates.begin(), candidates.end(),
              [](const BondCandidate& a, const BondCandidate& b) {
                  return a.confidence > b.confidence;
              });

    // Phase 2: add bonds with geometric validation
    constexpr double CONF_SKIP_GEOM = 0.4;   // above this, skip geometry checks
    constexpr double ACUTE_NONMETAL = 35.0;   // min angle for nonmetal bonds
    constexpr double ACUTE_METAL = 15.0;      // min angle for metal bonds
    constexpr double RING3_ANGLE_H = 95.0;    // max angle in H-containing 3-ring
    constexpr double RING3_ANGLE = 110.0;     // max angle in non-H 3-ring

    for (auto& [conf, ci, cj, d] : candidates) {
        // High confidence: add without checks
        if (conf >= CONF_SKIP_GEOM) {
            adj[ci].push_back(cj);
            adj[cj].push_back(ci);
            continue;
        }

        // If neither atom has neighbors, always add
        if (adj[ci].empty() && adj[cj].empty()) {
            adj[ci].push_back(cj);
            adj[cj].push_back(ci);
            continue;
        }

        bool reject = false;

        // Check 1: acute angle at both endpoints
        for (int endpoint : {ci, cj}) {
            int other = (endpoint == ci) ? cj : ci;
            bool has_metal = is_metal(atoms[ci].Z) || is_metal(atoms[cj].Z);
            double min_angle = has_metal ? ACUTE_METAL : ACUTE_NONMETAL;
            for (int nb : adj[endpoint]) {
                double ang = angle_at(atoms, nb, endpoint, other);
                if (ang < min_angle) {
                    reject = true;
                    break;
                }
            }
            if (reject) break;
        }
        if (reject) continue;

        // Check 2: 3-ring formation via common neighbors
        {
            std::set<int> ni(adj[ci].begin(), adj[ci].end());
            for (int nb : adj[cj]) {
                if (ni.count(nb)) {
                    // Common neighbor nb -> would form 3-ring ci-nb-cj
                    double a1 = angle_at(atoms, nb, ci, cj);
                    double a2 = angle_at(atoms, nb, cj, ci);
                    double a3 = angle_at(atoms, ci, nb, cj);
                    double max_ang = std::max({a1, a2, a3});

                    bool has_H = (atoms[ci].Z == 1 || atoms[cj].Z == 1 || atoms[nb].Z == 1);
                    double threshold = has_H ? RING3_ANGLE_H : RING3_ANGLE;

                    if (max_ang > threshold) {
                        reject = true;
                        break;
                    }
                }
            }
        }
        if (reject) continue;

        adj[ci].push_back(cj);
        adj[cj].push_back(ci);
    }
}

double Molecule::distance(int i, int j) const {
    const auto& a = atoms[i];
    const auto& b = atoms[j];
    double dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

double Molecule::angle(int i, int j, int k) const {
    Vec3 a{atoms[i].x, atoms[i].y, atoms[i].z};
    Vec3 b{atoms[j].x, atoms[j].y, atoms[j].z};
    Vec3 c{atoms[k].x, atoms[k].y, atoms[k].z};
    Vec3 ba = a - b;
    Vec3 bc = c - b;
    double cosang = ba.dot(bc) / (ba.length() * bc.length());
    cosang = std::clamp(cosang, -1.0, 1.0);
    return std::acos(cosang) * 180.0 / M_PI;
}

double Molecule::torsion(int i, int j, int k, int l) const {
    Vec3 a{atoms[i].x, atoms[i].y, atoms[i].z};
    Vec3 b{atoms[j].x, atoms[j].y, atoms[j].z};
    Vec3 c{atoms[k].x, atoms[k].y, atoms[k].z};
    Vec3 d{atoms[l].x, atoms[l].y, atoms[l].z};
    Vec3 b1 = b - a;
    Vec3 b2 = c - b;
    Vec3 b3 = d - c;
    Vec3 n1 = b1.cross(b2);
    Vec3 n2 = b2.cross(b3);
    double x = n1.dot(n2);
    double y = n1.cross(n2).dot(b2.normalized());
    return std::atan2(y, x) * 180.0 / M_PI;
}

std::vector<int> Molecule::downstream(int from, int to) const {
    // BFS from 'to', excluding 'from', to find the downstream component
    std::vector<bool> visited(size(), false);
    visited[from] = true;  // block traversal through 'from'
    std::queue<int> q;
    q.push(to);
    visited[to] = true;
    std::vector<int> component;
    while (!q.empty()) {
        int cur = q.front();
        q.pop();
        component.push_back(cur);
        for (int nb : adj[cur]) {
            if (!visited[nb]) {
                visited[nb] = true;
                q.push(nb);
            }
        }
    }
    return component;
}

bool Molecule::in_same_ring(int i, int j) const {
    if (!has_bond(i, j)) return false;
    // Remove edge i-j, check if i and j are still connected
    // (if yes, they're in a ring)
    std::vector<bool> visited(size(), false);
    std::queue<int> q;
    q.push(i);
    visited[i] = true;
    while (!q.empty()) {
        int cur = q.front();
        q.pop();
        for (int nb : adj[cur]) {
            // Skip the direct i-j edge
            if ((cur == i && nb == j) || (cur == j && nb == i)) continue;
            if (nb == j) return true;  // found j without using i-j edge
            if (!visited[nb]) {
                visited[nb] = true;
                q.push(nb);
            }
        }
    }
    return false;
}

EditResult Molecule::set_distance(int i, int j, double dist) {
    if (in_same_ring(i, j)) {
        return {false, "Cannot adjust: atoms " + std::to_string(i) + "-" + std::to_string(j) +
                            " are in a ring"};
    }

    double cur = distance(i, j);
    if (cur < 1e-12) return {false, "Atoms are at the same position"};

    Vec3 dir{atoms[j].x - atoms[i].x, atoms[j].y - atoms[i].y, atoms[j].z - atoms[i].z};
    dir = dir.normalized();
    double delta = dist - cur;

    // Move downstream of j
    auto ds = downstream(i, j);
    for (int idx : ds) {
        atoms[idx].x += dir.x * delta;
        atoms[idx].y += dir.y * delta;
        atoms[idx].z += dir.z * delta;
    }
    modified = true;
    return {true, ""};
}

EditResult Molecule::set_angle(int i, int j, int k, double deg) {
    if (has_bond(j, k) && in_same_ring(j, k)) {
        return {false, "Cannot adjust: atoms are in a ring"};
    }

    // Only atoms downstream of k (from j) move. If the reference atom i is part of
    // that set - e.g. i and k close a ring back through k without passing j - the
    // rotation would move i itself and distort the ring, so refuse.
    auto ds = downstream(j, k);
    if (std::find(ds.begin(), ds.end(), i) != ds.end()) {
        return {false, "Cannot adjust: atoms are in a ring"};
    }

    double cur = angle(i, j, k);
    double delta_rad = (deg - cur) * M_PI / 180.0;

    Vec3 a{atoms[i].x, atoms[i].y, atoms[i].z};
    Vec3 b{atoms[j].x, atoms[j].y, atoms[j].z};
    Vec3 c{atoms[k].x, atoms[k].y, atoms[k].z};
    Vec3 ba = a - b;
    Vec3 bc = c - b;
    Vec3 axis = ba.cross(bc);
    if (axis.length_sq() < 1e-6) {
        // Near-collinear - reuse last axis if available, else pick arbitrary
        if (last_angle_axis.length_sq() > 1e-12) {
            axis = last_angle_axis;
        } else {
            Vec3 ref = (std::abs(ba.x) < 0.9) ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
            axis = ba.cross(ref);
        }
    }
    axis = axis.normalized();
    last_angle_axis = axis;  // cache for next call

    Mat3 rot = Mat3::rotation_axis(axis, delta_rad);

    // Move downstream of k (from j) - ds computed and validated above
    for (int idx : ds) {
        Vec3 p{atoms[idx].x - b.x, atoms[idx].y - b.y, atoms[idx].z - b.z};
        Vec3 rp = rot * p;
        atoms[idx].x = rp.x + b.x;
        atoms[idx].y = rp.y + b.y;
        atoms[idx].z = rp.z + b.z;
    }
    modified = true;
    return {true, ""};
}

EditResult Molecule::set_torsion(int i, int j, int k, int l, double deg) {
    if (has_bond(j, k) && in_same_ring(j, k)) {
        return {false, "Cannot adjust: atoms are in a ring"};
    }

    // Only atoms downstream of k (from j) move; l legitimately does, but the fixed
    // reference atom i must not - if i is downstream, i and k close a ring, so refuse.
    auto ds = downstream(j, k);
    if (std::find(ds.begin(), ds.end(), i) != ds.end()) {
        return {false, "Cannot adjust: atoms are in a ring"};
    }

    double cur = torsion(i, j, k, l);
    double delta_rad = (deg - cur) * M_PI / 180.0;

    Vec3 b{atoms[j].x, atoms[j].y, atoms[j].z};
    Vec3 c{atoms[k].x, atoms[k].y, atoms[k].z};
    Vec3 axis = (c - b).normalized();
    if (axis.length_sq() < 1e-12) return {false, "Bond axis is zero-length"};

    Mat3 rot = Mat3::rotation_axis(axis, delta_rad);

    // Move downstream of k (from j) - ds computed and validated above
    for (int idx : ds) {
        Vec3 p{atoms[idx].x - b.x, atoms[idx].y - b.y, atoms[idx].z - b.z};
        Vec3 rp = rot * p;
        atoms[idx].x = rp.x + b.x;
        atoms[idx].y = rp.y + b.y;
        atoms[idx].z = rp.z + b.z;
    }
    modified = true;
    return {true, ""};
}

void Molecule::mirror() {
    // Reflect through the xy-plane at the centroid: every reflection gives the same
    // enantiomer up to a rigid rotation, so z is as good a plane as any, and keeping
    // the centroid fixed means the camera doesn't jump.
    double cx, cy, cz;
    centroid(cx, cy, cz);
    for (auto& a : atoms) a.z = 2 * cz - a.z;
    modified = true;
}

void Molecule::centroid(double& cx, double& cy, double& cz) const {
    cx = cy = cz = 0;
    if (atoms.empty()) return;
    for (const auto& a : atoms) {
        cx += a.x;
        cy += a.y;
        cz += a.z;
    }
    int n = size();
    cx /= n;
    cy /= n;
    cz /= n;
}

}  // namespace xyzedit
