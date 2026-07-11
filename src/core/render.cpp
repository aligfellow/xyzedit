#include "core/render.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "core/colors.h"
#include "core/constants.h"
#include "core/elements.h"
#include "core/settings.h"

namespace xyzedit {

// HLS-based shading like xyzrender: lighten shifts hue toward yellow (60 deg),
// raises lightness, lowers saturation; darken shifts toward blue (240) the other
// way. Gives atoms a spherical highlight/shadow without leaving the colour space.
static void rgb_to_hls(double r, double g, double b, double& h, double& l, double& s) {
    double mx = std::max({r, g, b}), mn = std::min({r, g, b});
    l = (mx + mn) / 2.0;
    if (mx == mn) { h = s = 0.0; return; }
    double d = mx - mn;
    s = l > 0.5 ? d / (2.0 - mx - mn) : d / (mx + mn);
    if (mx == r)      h = (g - b) / d + (g < b ? 6.0 : 0.0);
    else if (mx == g) h = (b - r) / d + 2.0;
    else              h = (r - g) / d + 4.0;
    h *= 60.0;
}
static double hue2rgb(double p, double q, double t) {
    if (t < 0) t += 1;
    if (t > 1) t -= 1;
    if (t < 1.0 / 6) return p + (q - p) * 6 * t;
    if (t < 1.0 / 2) return q;
    if (t < 2.0 / 3) return p + (q - p) * (2.0 / 3 - t) * 6;
    return p;
}
static void hls_to_rgb(double h, double l, double s, double& r, double& g, double& b) {
    h /= 360.0;
    if (s == 0) { r = g = b = l; return; }
    double q = l < 0.5 ? l * (1 + s) : l + s - l * s;
    double p = 2 * l - q;
    r = hue2rgb(p, q, h + 1.0 / 3); g = hue2rgb(p, q, h); b = hue2rgb(p, q, h - 1.0 / 3);
}
static void shade(unsigned char& r, unsigned char& g, unsigned char& b,
                  double strength, bool lighten) {
    double h, l, s;
    rgb_to_hls(r / 255.0, g / 255.0, b / 255.0, h, l, s);
    // Lightness always. The warm/cool hue+saturation shift is gated by the atom's own
    // saturation (satw: 0 for greys .. 1 for vivid), so grey atoms — including
    // fog-tinted near-greys — stay neutral rather than revealing their undefined hue
    // as a spurious orange (shadow) or yellow (highlight).
    const double satw = std::clamp((s - 0.05) / 0.15, 0.0, 1.0);
    const double target_hue = lighten ? 60.0 : 240.0;
    double d = std::fmod((target_hue - h + 180.0), 360.0) - 180.0;
    h = std::fmod(h + d * 0.2 * strength * satw + 360.0, 360.0);
    if (lighten) { l = l + 0.2 * strength * (1 - l); s = s * (1 - 0.2 * strength); }
    else         { l = std::max(0.0, l * (1 - 0.2 * strength * 3));
                   s = s + (1 - s) * 0.2 * strength * satw; }
    double rr, gg, bb;
    hls_to_rgb(h, std::clamp(l, 0.0, 1.0), std::clamp(s, 0.0, 1.0), rr, gg, bb);
    r = static_cast<unsigned char>(std::clamp(rr, 0.0, 1.0) * 255);
    g = static_cast<unsigned char>(std::clamp(gg, 0.0, 1.0) * 255);
    b = static_cast<unsigned char>(std::clamp(bb, 0.0, 1.0) * 255);
}

// Loop-invariant fog inputs, computed once per scene instead of per atom/bond.
struct FogCtx {
    double strength;
    unsigned char bgr, bgg, bgb;
};

// depth = distance behind the front atom (Å); ctx_mul = 1.0 atoms, 0.75 bonds.
static void fog_color(uint32_t base_rgb, double depth, double z_range, const FogCtx& fc,
                      double ctx_mul, unsigned char& r, unsigned char& g, unsigned char& b) {
    double nd = std::clamp((depth - constants::kFogNear) / z_range, 0.0, 1.0);
    double f = fc.strength * nd * ctx_mul;
    double fog = std::min(f * f, constants::kMaxFog);
    unsigned char br = (base_rgb >> 16) & 0xFF;
    unsigned char bg_c = (base_rgb >> 8) & 0xFF;
    unsigned char bb = base_rgb & 0xFF;
    r = static_cast<unsigned char>(br * (1.0 - fog) + fc.bgr * fog);
    g = static_cast<unsigned char>(bg_c * (1.0 - fog) + fc.bgg * fog);
    b = static_cast<unsigned char>(bb * (1.0 - fog) + fc.bgb * fog);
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
                        bool show_numbers, bool show_symbols, bool show_bonds_flag,
                        bool show_lengths, double font_scale,
                        uint32_t bg_color) {
    RenderScene scene;
    if (mol.empty()) return scene;

    // Hot path (every drag frame / playback tick): hoist the per-scene constants
    // out of the atom/bond loops.
    const RenderSettings& st = settings();
    const FogCtx fc = {st.fog_strength,
                       static_cast<unsigned char>((bg_color >> 16) & 0xFF),
                       static_cast<unsigned char>((bg_color >> 8) & 0xFF),
                       static_cast<unsigned char>(bg_color & 0xFF)};

    // Outline ring thickness (px), scaled with zoom and atom size so it stays
    // proportional; 0 width => no ring. Shared by both frontends' outline draw.
    // outline_unit_px is the width=1 equivalent — the floor for a selection ring so
    // it stays visible even when the outline is off.
    scene.outline_unit_px = (zoom / constants::kDefaultZoom) * st.atom_scale;
    scene.outline_px = st.outline_width * scene.outline_unit_px;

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
        // Zoom-scaled line width (same for every bond), shared by both frontends.
        const int bond_w = std::max(1, static_cast<int>(
            st.bond_width * zoom / constants::kDefaultZoom + 0.5));
        const double as = st.atom_scale;
        const uint32_t bond_rgb = st.bond_color ? st.bond_color : 0x808080;
        scene.bonds.reserve(mol.size() * 2);
        for (int i = 0; i < mol.size(); ++i) {
            for (int j : mol.adj[i]) {
                if (j <= i) continue;
                const auto& ai = draw_atoms[i];
                const auto& aj = draw_atoms[j];

                // Clip bond at the 3D sphere surfaces (matching the drawn radius,
                // incl. the user's atom_scale) so bonds meet atoms cleanly at any size.
                double si = (ai.Z == 1) ? constants::kAtomScaleH : constants::kAtomScaleHeavy;
                double ri3 = vdw_radius(ai.Z) * si * as;
                double sj = (aj.Z == 1) ? constants::kAtomScaleH : constants::kAtomScaleHeavy;
                double rj3 = vdw_radius(aj.Z) * sj * as;

                // 3D distance from screen deltas and z
                double dx = aj.sx - ai.sx, dy = aj.sy - ai.sy;
                double dz = aj.sz - ai.sz;
                double len3 = std::sqrt((dx * dx + dy * dy) / (zoom * zoom) + dz * dz);
                if (len3 < ri3 + rj3) continue;

                // Screen offset = 2D delta * (3D_radius / 3D_distance)
                double fi = ri3 / len3, fj = rj3 / len3;

                double avg_depth = max_z - (ai.sz + aj.sz) / 2.0;
                unsigned char r, g, b;
                fog_color(bond_rgb, avg_depth, z_range, fc, 0.75, r, g, b);
                double bond_sz = (ai.sz + aj.sz) / 2.0;
                scene.bonds.push_back({ai.sx + dx * fi, ai.sy + dy * fi,
                                       aj.sx - dx * fj, aj.sy - dy * fj,
                                       r, g, b, bond_sz, bond_w});
            }
        }
    }

    // Atoms. O(1) selection membership — a linear find per atom degrades to
    // O(N^2) per frame on select-all of a large molecule.
    std::vector<char> sel_mask(mol.size(), 0);
    for (int idx : selection)
        if (idx >= 0 && idx < mol.size()) sel_mask[idx] = 1;
    auto is_selected = [&](int idx) { return sel_mask[idx] != 0; };
    scene.atoms.reserve(mol.size());

    for (int oi = 0; oi < mol.size(); ++oi) {
        const auto& da = draw_atoms[oi];
        double scale = (da.Z == 1) ? constants::kAtomScaleH : constants::kAtomScaleHeavy;
        double radius = vdw_radius(da.Z) * zoom * scale * st.atom_scale;
        if (radius < constants::kMinAtomRadius) radius = constants::kMinAtomRadius;

        double depth = max_z - da.sz;
        uint32_t base_color = cpk_color(da.Z);
        unsigned char r, g, b;
        fog_color(base_color, depth, z_range, fc, 1.0, r, g, b);

        // Spherical shading: highlight (centre) and shadow (edge) from the fogged base.
        unsigned char hr = r, hg = g, hb = b, sr = r, sg = g, sb = b;
        double grad = st.gradient_strength;
        if (grad > 0.0) {
            shade(hr, hg, hb, grad, /*lighten=*/true);
            shade(sr, sg, sb, grad, /*lighten=*/false);
        }

        // Grade CPK toward the palette *after* shading, so the highlight/shadow (yellow/
        // blue) casts get muted with the base rather than sitting on top of a muted atom.
        // A few HSV ops per atom in build_scene (not the draw path). Overrides untouched.
        const double at = st.atom_theme;
        if (at > 0.0 && !element_overridden(da.Z)) {
            auto th = [&](unsigned char& cr, unsigned char& cg, unsigned char& cb) {
                uint32_t c = colors::themed_atom((cr << 16) | (cg << 8) | cb, at);
                cr = (c >> 16) & 0xFF; cg = (c >> 8) & 0xFF; cb = c & 0xFF;
            };
            th(r, g, b);
            if (grad > 0.0) { th(hr, hg, hb); th(sr, sg, sb); }
        }

        int ring = 0;
        if (is_selected(da.idx)) {
            bool is_first = (!selection.empty() && selection[0] == da.idx);
            ring = (!is_first && highlight_expendable) ? 2 : 1;
        }

        // Embed label in atom for Z-correct drawing ("C3" when both toggles are on)
        std::string lbl;
        unsigned char lr = 0, lg = 0, lb = 0;
        int lsz = 0;
        if (show_numbers || show_symbols) {
            lsz = std::clamp(static_cast<int>(zoom * constants::kAtomLabelZoomScale * font_scale),
                            constants::kAtomLabelSizeMin, constants::kAtomLabelSizeMax);
            contrast_text(r, g, b, lr, lg, lb);
            if (show_symbols) lbl = mol.atoms[da.idx].symbol;
            if (show_numbers) lbl += std::to_string(da.idx);
        }
        // Element-based cel-shade bands (H is small -> fewer). atom_shading level:
        // 0 flat, 1/2 simple (H flat, heavier 2), 3/4 full (H2, heavier 3); the
        // odd/even pairs differ only in drag behaviour (handled by the frontend).
        // Zero intensity draws flat too (nothing to shade) and saves the ops.
        int base = (da.Z == 1) ? 2 : 3;
        int cel_stops = (st.atom_shading >= 3) ? base
                      : (st.atom_shading >= 1) ? base - 1 : 1;
        if (grad <= 0.0) cel_stops = 1;
        scene.atoms.push_back({da.idx, da.sx, da.sy, da.sz, radius, r, g, b, ring,
                               lbl, lr, lg, lb, lsz, hr, hg, hb, sr, sg, sb, cel_stops});
    }

    // Build unified draw order (back to front by z-depth)
    scene.draw_order.reserve(scene.bonds.size() + scene.atoms.size());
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

        scene.labels.reserve(scene.bonds.size());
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
