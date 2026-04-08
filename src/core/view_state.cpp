#include "core/view_state.h"

#include <algorithm>
#include <cmath>

#include "core/constants.h"
#include "core/elements.h"

namespace xyzedit {

void ViewState::reset(const Molecule& mol, int viewport_w, int viewport_h) {
    rotation = Mat3::identity();
    zoom = constants::kDefaultZoom;
    pan_x = pan_y = 0;
    if (!mol.empty()) {
        mol.centroid(center_x, center_y, center_z);
        double max_extent = 0;
        for (const auto& a : mol.atoms) {
            double dx = a.x - center_x, dy = a.y - center_y, dz = a.z - center_z;
            double ext = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (ext > max_extent) max_extent = ext;
        }
        if (max_extent > 0.1) {
            double viewport_size = std::min(viewport_w, viewport_h) * constants::kAutoZoomMarginFactor;
            zoom = viewport_size / max_extent;
        }
    } else {
        center_x = center_y = center_z = 0;
    }
}

void ViewState::update_center(const Molecule& mol) {
    if (!mol.empty())
        mol.centroid(center_x, center_y, center_z);
}

int ViewState::pick_atom(const Molecule& mol, double screen_cx, double screen_cy,
                         int mx, int my) const {
    int best = -1;
    double best_z = -1e30;
    for (int i = 0; i < mol.size(); ++i) {
        const auto& a = mol.atoms[i];
        Vec3 p{a.x - center_x, a.y - center_y, a.z - center_z};
        Vec3 rp = rotation * p;
        double sx = screen_cx + rp.x * zoom;
        double sy = screen_cy - rp.y * zoom;
        double scale = (a.Z == 1) ? constants::kAtomScaleH : constants::kAtomScaleHeavy;
        double radius = vdw_radius(a.Z) * zoom * scale;
        if (radius < constants::kMinPickRadius) radius = constants::kMinPickRadius;
        double dx = mx - sx, dy = my - sy;
        if (dx * dx + dy * dy <= radius * radius && rp.z > best_z) {
            best_z = rp.z;
            best = i;
        }
    }
    return best;
}

}  // namespace xyzedit
