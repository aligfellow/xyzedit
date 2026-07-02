#include "core/render.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "core/constants.h"
#include "core/elements.h"
#include "core/settings.h"

namespace xyzedit {

static void fog_color(uint32_t base_rgb, double z_norm, uint32_t bg,
                      unsigned char& r, unsigned char& g, unsigned char& b) {
    double fog = std::clamp(1.0 - z_norm, 0.0, 1.0) * constants::kFogOpacity;
    unsigned char br = (base_rgb >> 16) & 0xFF;
    unsigned char bg_c = (base_rgb >> 8) & 0xFF;
    unsigned char bb = base_rgb & 0xFF;
    unsigned char bgr = (bg >> 16) & 0xFF;
    unsigned char bgg = (bg >> 8) & 0xFF;
    unsigned char bgb = bg & 0xFF;
    r = static_cast<unsigned char>(br * (1.0 - fog) + bgr * fog);
    g = static_cast<unsigned char>(bg_c * (1.0 - fog) + bgg * fog);
    b = static_cast<unsigned char>(bb * (1.0 - fog) + bgb * fog);
}

static void contrast_text(unsigned char bg_r, unsigned char bg_g, unsigned char bg_b,
                          unsigned char& r, unsigned char& g, unsigned char& b) {
    double lum = 0.299 * bg_r + 0.587 * bg_g + 0.114 * bg_b;
    if (lum > 140) { r = 30; g = 30; b = 30; }
    else { r = 230; g = 230; b = 230; }
}

RenderScene build_scene(const Molecule& mol, const Mat3& rotation,
                        double zoom, double pan_x, double pan_y,
                        double center_x, double center_y, double center_z,
                        double view_cx, double view_cy,
                        const std::vector<int>& selection,
                        bool highlight_expendable,
                        bool show_numbers, bool show_bonds_flag,
                        bool show_lengths, double font_scale,
                        uint32_t bg_color) {
    RenderScene scene;
    if (mol.empty()) return scene;

    struct DrawAtom {
        int idx;
        double sx, sy, sz;
        int Z;
    };
    std::vector<DrawAtom> draw_atoms(mol.size());

    double min_z = 1e30, max_z = -1e30;
    for (int i = 0; i < mol.size(); ++i) {
        const auto& a = mol.atoms[i];
        Vec3 p{a.x - center_x, a.y - center_y, a.z - center_z};
        Vec3 rp = rotation * p;
        double sx = view_cx + rp.x * zoom + pan_x;
        double sy = view_cy - rp.y * zoom + pan_y;
        draw_atoms[i] = {i, sx, sy, rp.z, a.Z};
        if (rp.z < min_z) min_z = rp.z;
        if (rp.z > max_z) max_z = rp.z;
    }

    double z_range = max_z - min_z;
    if (z_range < 0.01) z_range = 1.0;

    // Bonds - clipped to atom surfaces
    if (show_bonds_flag) {
        for (int i = 0; i < mol.size(); ++i) {
            for (int j : mol.adj[i]) {
                if (j <= i) continue;
                const auto& ai = draw_atoms[i];
                const auto& aj = draw_atoms[j];

                // Clip bond at 3D sphere surfaces, then project
                double si = (ai.Z == 1) ? constants::kAtomScaleH : constants::kAtomScaleHeavy;
                double ri3 = vdw_radius(ai.Z) * si;
                double sj = (aj.Z == 1) ? constants::kAtomScaleH : constants::kAtomScaleHeavy;
                double rj3 = vdw_radius(aj.Z) * sj;

                // 3D distance from screen deltas and z
                double dx = aj.sx - ai.sx, dy = aj.sy - ai.sy;
                double dz = aj.sz - ai.sz;
                double len3 = std::sqrt((dx * dx + dy * dy) / (zoom * zoom) + dz * dz);
                if (len3 < ri3 + rj3) continue;

                // Screen offset = 2D delta * (3D_radius / 3D_distance)
                double fi = ri3 / len3, fj = rj3 / len3;

                double avg_z = (ai.sz + aj.sz - 2 * min_z) / (2 * z_range);
                unsigned char r, g, b;
                fog_color(0xC0C0C0, avg_z, bg_color, r, g, b);
                double bond_sz = (ai.sz + aj.sz) / 2.0;
                scene.bonds.push_back({ai.sx + dx * fi, ai.sy + dy * fi,
                                       aj.sx - dx * fj, aj.sy - dy * fj,
                                       r, g, b, bond_sz});
            }
        }
    }

    // Atoms
    auto is_selected = [&](int idx) {
        return std::find(selection.begin(), selection.end(), idx) != selection.end();
    };

    for (int oi = 0; oi < mol.size(); ++oi) {
        const auto& da = draw_atoms[oi];
        double scale = (da.Z == 1) ? constants::kAtomScaleH : constants::kAtomScaleHeavy;
        double radius = vdw_radius(da.Z) * zoom * scale * settings().atom_scale;
        if (radius < constants::kMinAtomRadius) radius = constants::kMinAtomRadius;

        double z_norm = (da.sz - min_z) / z_range;
        uint32_t base_color = cpk_color(da.Z);
        unsigned char r, g, b;
        fog_color(base_color, z_norm, bg_color, r, g, b);

        int ring = 0;
        if (is_selected(da.idx)) {
            bool is_first = (!selection.empty() && selection[0] == da.idx);
            ring = (!is_first && highlight_expendable) ? 2 : 1;
        }

        // Embed label in atom for Z-correct drawing
        std::string lbl;
        unsigned char lr = 0, lg = 0, lb = 0;
        int lsz = 0;
        if (show_numbers) {
            lsz = std::clamp(static_cast<int>(zoom * constants::kAtomLabelZoomScale * font_scale),
                            constants::kAtomLabelSizeMin, constants::kAtomLabelSizeMax);
            contrast_text(r, g, b, lr, lg, lb);
            lbl = std::to_string(da.idx);
        }
        scene.atoms.push_back({da.idx, da.sx, da.sy, da.sz, radius, r, g, b, ring,
                               lbl, lr, lg, lb, lsz});
    }

    // Build unified draw order (back to front by z-depth)
    for (int i = 0; i < static_cast<int>(scene.bonds.size()); ++i)
        scene.draw_order.push_back({DrawCommand::BOND, i, scene.bonds[i].sz});
    for (int i = 0; i < static_cast<int>(scene.atoms.size()); ++i)
        scene.draw_order.push_back({DrawCommand::ATOM, i, scene.atoms[i].sz});
    std::sort(scene.draw_order.begin(), scene.draw_order.end(),
              [](const DrawCommand& a, const DrawCommand& b) { return a.sz < b.sz; });

    // Bond length labels
    if (show_lengths && show_bonds_flag) {
        int bfsz = std::clamp(static_cast<int>(zoom * constants::kBondLabelZoomScale * font_scale),
                              constants::kBondLabelSizeMin, constants::kBondLabelSizeMax);
        unsigned char bgr = (bg_color >> 16) & 0xFF;
        unsigned char bgg = (bg_color >> 8) & 0xFF;
        unsigned char bgb = bg_color & 0xFF;
        unsigned char tr, tg, tb;
        contrast_text(bgr, bgg, bgb, tr, tg, tb);

        for (int i = 0; i < mol.size(); ++i) {
            for (int j : mol.adj[i]) {
                if (j <= i) continue;
                const auto& ai = draw_atoms[i];
                const auto& aj = draw_atoms[j];
                double mx = (ai.sx + aj.sx) / 2;
                double my = (ai.sy + aj.sy) / 2;
                double bdx = aj.sx - ai.sx, bdy = aj.sy - ai.sy;
                double bl = std::sqrt(bdx * bdx + bdy * bdy);
                if (bl > 1e-3) {
                    mx += (-bdy / bl) * bfsz * constants::kBondLabelOffsetScale;
                    my += (bdx / bl) * bfsz * constants::kBondLabelOffsetScale;
                }
                char buf[16];
                snprintf(buf, sizeof(buf), "%.3f", mol.distance(i, j));
                scene.labels.push_back({mx, my, buf, tr, tg, tb, bfsz});
            }
        }
    }

    return scene;
}

}  // namespace xyzedit
