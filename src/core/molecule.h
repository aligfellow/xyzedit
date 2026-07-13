#pragma once

#include <string>
#include <vector>

#include "core/math3d.h"

namespace xyzedit {

struct Atom {
    int Z;              // atomic number
    double x, y, z;     // coordinates in Angstroms
    std::string symbol; // element symbol
};

struct EditResult {
    bool ok;
    std::string msg;
};

class Molecule {
public:
    std::vector<Atom> atoms;
    std::vector<std::vector<int>> adj;  // bond adjacency list
    std::string filename;
    bool modified = false;

    // Atoms
    int add_atom(int Z, double x, double y, double z);
    void remove_atom(int idx);
    int size() const { return static_cast<int>(atoms.size()); }
    bool empty() const { return atoms.empty(); }

    // Bonds
    void add_bond(int i, int j);
    void remove_bond(int i, int j);
    bool has_bond(int i, int j) const;
    void detect_bonds();

    // Geometry queries
    double distance(int i, int j) const;
    double angle(int i, int j, int k) const;
    double torsion(int i, int j, int k, int l) const;

    // Geometry editing (returns error if ring detected)
    EditResult set_distance(int i, int j, double dist);
    EditResult set_angle(int i, int j, int k, double deg);
    EditResult set_torsion(int i, int j, int k, int l, double deg);

    // Reflect the whole molecule through a plane at its centroid (gives the enantiomer)
    void mirror();

    // Graph queries
    std::vector<int> downstream(int from, int to) const;
    bool in_same_ring(int i, int j) const;

    // Compute centroid of all atoms
    void centroid(double& cx, double& cy, double& cz) const;

    // Cached rotation axis for angle editing near collinear
    Vec3 last_angle_axis{0, 0, 0};
};

}  // namespace xyzedit
