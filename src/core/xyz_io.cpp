#include "core/xyz_io.h"

#include <fstream>
#include <sstream>
#include <stdexcept>

#include "core/elements.h"

namespace xyzedit {

Molecule read_xyz(const std::string& path) {
    std::ifstream in(path);
    if (!in.is_open()) {
        throw std::runtime_error("Cannot open file: " + path);
    }

    std::string line;

    // Line 1: atom count
    if (!std::getline(in, line)) {
        throw std::runtime_error("Empty XYZ file: " + path);
    }
    int natoms = 0;
    try {
        natoms = std::stoi(line);
    } catch (...) {
        throw std::runtime_error("Invalid atom count in XYZ file: " + path);
    }

    // Line 2: comment (skip)
    std::getline(in, line);

    Molecule mol;
    mol.filename = path;

    for (int i = 0; i < natoms; ++i) {
        if (!std::getline(in, line)) {
            throw std::runtime_error("Unexpected end of XYZ file at atom " + std::to_string(i));
        }
        std::istringstream iss(line);
        std::string sym;
        double x, y, z;
        if (!(iss >> sym >> x >> y >> z)) {
            throw std::runtime_error("Invalid atom line " + std::to_string(i + 3) + ": " + line);
        }
        int Z = element_number(sym);
        mol.add_atom(Z, x, y, z);
    }

    mol.detect_bonds();
    mol.modified = false;
    return mol;
}

void write_xyz(const Molecule& mol, const std::string& path) {
    std::ofstream out(path);
    if (!out.is_open()) {
        throw std::runtime_error("Cannot write file: " + path);
    }

    out << mol.size() << "\n";
    out << mol.filename << "\n";

    for (const auto& atom : mol.atoms) {
        out << atom.symbol << "    " << atom.x << "    " << atom.y << "    " << atom.z << "\n";
    }
}

std::vector<Molecule> read_xyz_trajectory(const std::string& path) {
    std::ifstream in(path);
    if (!in.is_open()) {
        throw std::runtime_error("Cannot open file: " + path);
    }

    std::vector<Molecule> frames;
    std::string line;

    while (std::getline(in, line)) {
        // Skip blank lines between frames
        if (line.empty() || line.find_first_not_of(" \t\r\n") == std::string::npos)
            continue;

        int natoms = 0;
        try { natoms = std::stoi(line); } catch (...) { break; }

        // Comment line
        std::string comment;
        if (!std::getline(in, comment)) break;

        Molecule mol;
        mol.filename = path;
        bool ok = true;
        for (int i = 0; i < natoms; ++i) {
            if (!std::getline(in, line)) { ok = false; break; }
            std::istringstream iss(line);
            std::string sym;
            double x, y, z;
            if (!(iss >> sym >> x >> y >> z)) { ok = false; break; }
            mol.add_atom(element_number(sym), x, y, z);
        }
        if (!ok) break;

        mol.detect_bonds();
        mol.modified = false;
        frames.push_back(std::move(mol));
    }

    if (frames.empty()) {
        throw std::runtime_error("No valid frames in: " + path);
    }
    return frames;
}

int count_xyz_frames(const std::string& path) {
    std::ifstream in(path);
    if (!in.is_open()) return 0;

    int count = 0;
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        int natoms = 0;
        try { natoms = std::stoi(line); } catch (...) { break; }
        // Skip comment + atom lines
        for (int i = 0; i <= natoms; ++i) {
            if (!std::getline(in, line)) return count;
        }
        count++;
    }
    return count;
}

}  // namespace xyzedit
