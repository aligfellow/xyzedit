#include "core/app_host.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <iostream>

#include "core/commands.h"
#include "core/completion.h"
#include "core/constants.h"
#include "core/elements.h"
#include "core/xyz_io.h"
#include "core/fragments.h"
#include "core/hydrogens.h"
#include "core/math3d.h"
#include "core/paths.h"
#include "core/selection.h"
#include "core/settings.h"
#include "core/string_utils.h"
#ifdef HAS_RDKIT
#include "core/smiles.h"
#endif

namespace xyzedit {

// Warnings repeated across the mode/playback gates — single source for the wording.
static constexpr const char* kReadOnlyWarn = "Read mode - press i to edit";
static constexpr const char* kOptRunningWarn = "Optimization running - please wait";
static constexpr const char* kNoFramesWarn = "Not a multi-frame file";

Molecule AppHost::clipboard_;

// --- Shared utility methods ---

void AppHost::redraw() {
    get_view().update_center(mol);
    do_redraw();
}

void AppHost::push_undo() { history.push(mol); }

void AppHost::do_undo() {
    // Frame navigation clears history, so undo here could only resurrect a stale edit.
    if (in_read_mode()) { set_warning(kReadOnlyWarn); return; }
    if (history.undo(mol)) {
        last_merge_start.reset();
        last_merge_end.reset();
        clear_selection();
        redraw();
        update_title();
        set_status("Undo");
    } else {
        set_warning("Nothing to undo");
    }
}

void AppHost::do_redo() {
    if (in_read_mode()) { set_warning(kReadOnlyWarn); return; }
    if (history.redo(mol)) {
        last_merge_start.reset();
        last_merge_end.reset();
        clear_selection();
        redraw();
        update_title();
        set_status("Redo");
    } else {
        set_warning("Nothing to redo");
    }
}

bool AppHost::edits_allowed() {
    if (opt.running) {
        set_warning(kOptRunningWarn);
        return false;
    }
    if (in_read_mode()) {
        set_warning(kReadOnlyWarn);
        return false;
    }
    return true;
}

void AppHost::copy_selection() {
    const auto sel = prune_selection(mol, get_selection());
    if (sel.empty()) { set_warning("Select atoms to copy"); return; }

    Molecule copied;
    std::vector<int> remap(mol.size(), -1);
    for (int idx : sel) {
        if (remap[idx] >= 0) continue;
        const auto& atom = mol.atoms[idx];
        remap[idx] = copied.add_atom(atom.Z, atom.x, atom.y, atom.z);
    }
    for (int idx : sel)
        for (int nb : mol.adj[idx])
            if (remap[nb] >= 0 && remap[idx] < remap[nb])
                copied.add_bond(remap[idx], remap[nb]);
    clipboard_ = std::move(copied);
    set_status("Copied " + std::to_string(clipboard_.size()) + " atoms");
}

void AppHost::paste_selection() {
    if (!edits_allowed()) return;
    if (clipboard_.empty()) { set_warning("No atoms copied"); return; }

    const Vec3 old_center{get_view().center_x, get_view().center_y, get_view().center_z};
    const bool was_empty = mol.empty();
    Vec3 position;
    clipboard_.centroid(position.x, position.y, position.z);
    push_undo();
    const auto result = add_fragment(mol, clipboard_, position);
    if (!result.ok) { set_warning(result.msg); return; }
    merge_pending = false;
    add_pending = false;
    swap_pending = false;
    last_merge_start.reset();
    last_merge_end.reset();
    nudge_active_ = false;
    finish_add(result, was_empty, old_center);
    on_fragment_changed();
    on_selection_changed();
    set_status("Pasted " + std::to_string(clipboard_.size()) + " atoms");
}

// --- Read mode / chrome / playback ---

void AppHost::enter_read_mode() {
    if (in_read_mode()) return;
    if (opt.running) { set_warning(kOptRunningWarn); return; }
    mode = AppMode::Read;
    // A stray click must not place a fragment or swap an element mid-viewing.
    merge_pending = false;
    add_pending = false;
    swap_pending = false;
    swap_element = 0;
    saved_sidebar_visible_ = sidebar_visible;
    set_sidebar_visible(false);
    on_mode_changed();
    update_title();
    set_status("-- READ --  Enter/Bksp step | Space play | i edit");
    redraw();
}

void AppHost::exit_read_mode() {
    if (!in_read_mode()) return;
    stop_play();
    mode = AppMode::Edit;
    set_sidebar_visible(saved_sidebar_visible_);
    on_mode_changed();
    update_title();
    set_status("Edit mode");
    redraw();
}

void AppHost::toggle_read_mode() {
    if (in_read_mode()) exit_read_mode();
    else enter_read_mode();
}

void AppHost::set_sidebar_visible(bool v) {
    if (sidebar_visible == v) return;
    sidebar_visible = v;
    on_chrome_changed();
}

void AppHost::toggle_play() {
    if (playing) {
        stop_play();
        frame_status();
        redraw();
        return;
    }
    if (!is_multiframe()) { set_warning(kNoFramesWarn); return; }
    if (opt.running) { set_warning(kOptRunningWarn); return; }
    playing = true;
    on_play_changed();
    // At the end, Space replays from the first frame.
    if (*frame_idx >= static_cast<int>(frames.size()) - 1) {
        goto_frame(0);
    } else {
        frame_status();
        redraw();
    }
}

void AppHost::stop_play() {
    if (!playing) return;
    playing = false;
    on_play_changed();
}

bool AppHost::play_tick() {
    if (!playing) return false;
    if (opt.running) { stop_play(); return false; }  // never race the opt preview
    // Playback stays within the current file; Enter/:n cross files explicitly.
    if (!(frame_idx && *frame_idx < static_cast<int>(frames.size()) - 1)) {
        stop_play();
        set_status("End - Space replays");
        redraw();
        return false;
    }
    goto_frame(*frame_idx + 1);
    return playing;
}

void AppHost::play_speed(int dir) {
    static constexpr double kLadder[] = {1, 2, 5, 10, 20, 40};
    constexpr int n = static_cast<int>(sizeof(kLadder) / sizeof(kLadder[0]));
    int idx = 0;
    for (int i = 1; i < n; ++i)
        if (std::abs(kLadder[i] - play_fps) < std::abs(kLadder[idx] - play_fps)) idx = i;
    idx = std::clamp(idx + dir, 0, n - 1);
    play_fps = kLadder[idx];
    if (playing) on_play_changed();  // re-arm the clock at the new rate
    char buf[32];
    snprintf(buf, sizeof(buf), "Speed %g fps", play_fps);
    set_status(buf);
    redraw();
}

bool AppHost::handle_shared_escape() {
    if (opt.running) {
        opt.cancel.store(true, std::memory_order_release);
        set_status("Cancelling optimization...");
        return true;
    }
    if (playing) {
        stop_play();
        frame_status();
        redraw();
        return true;
    }
    return false;
}

std::string AppHost::title_text() const {
    std::string t = "xyzedit";
    if (!filepath.empty()) {
        t += " - " + filepath;
        if (is_multiframe())
            t += " [" + std::to_string(*frame_idx + 1) + "/" + std::to_string(total_frames) + "]";
        if (mol.modified) t += " [modified]";
    }
    return t;
}

const char* AppHost::key_hint() const {
    return in_read_mode()
        ? "Enter/Bksp frame | Space play | +/- speed | f fit | :j N jump | i edit | :sb sidebar"
        : ": cmd | R/Shift+L box | L/M rotate | g/G grow/shrink | 1/2 zoom | f fit | wasd pan | n t b l z | v read";
}

std::string AppHost::read_hud_text() const {
    if (!is_multiframe()) return "READ";
    char buf[48];
    if (playing)
        snprintf(buf, sizeof(buf), "> %g fps  %d/%d", play_fps, *frame_idx + 1, total_frames);
    else
        snprintf(buf, sizeof(buf), "%d/%d", *frame_idx + 1, total_frames);
    return buf;
}

int AppHost::read_hud_progress(int track_px) const {
    if (!is_multiframe()) return -1;
    return static_cast<int>(track_px * static_cast<double>(*frame_idx) /
                            (static_cast<int>(frames.size()) - 1));
}

bool AppHost::dispatch_action(InputAction action) {
    ViewState& view = get_view();
    switch (action) {
        case InputAction::RotateUp:    view.rotation = Mat3::rotation_x(-constants::kRotationStep) * view.rotation; redraw(); return true;
        case InputAction::RotateDown:  view.rotation = Mat3::rotation_x( constants::kRotationStep) * view.rotation; redraw(); return true;
        case InputAction::RotateLeft:  view.rotation = Mat3::rotation_y(-constants::kRotationStep) * view.rotation; redraw(); return true;
        case InputAction::RotateRight: view.rotation = Mat3::rotation_y( constants::kRotationStep) * view.rotation; redraw(); return true;

        case InputAction::PanUp:    view.pan_y -= constants::kPanStep; redraw(); return true;
        case InputAction::PanDown:  view.pan_y += constants::kPanStep; redraw(); return true;
        case InputAction::PanLeft:  view.pan_x -= constants::kPanStep; redraw(); return true;
        case InputAction::PanRight: view.pan_x += constants::kPanStep; redraw(); return true;

        case InputAction::ZoomIn:  view.zoom = std::clamp(view.zoom * constants::kScrollZoomIn,  constants::kZoomMin, constants::kZoomMax); redraw(); return true;
        case InputAction::ZoomOut: view.zoom = std::clamp(view.zoom * constants::kScrollZoomOut, constants::kZoomMin, constants::kZoomMax); redraw(); return true;

        // Camera-only re-fit: unlike the new-file reset the selection is kept.
        case InputAction::ResetView: {
            int vw, vh;
            viewport_size(vw, vh);
            view.reset(mol, vw, vh);
            redraw();
            return true;
        }

        case InputAction::ToggleNumbers: view.show_numbers = !view.show_numbers; on_view_changed(); redraw(); return true;
        case InputAction::ToggleSymbols: view.show_symbols = !view.show_symbols; on_view_changed(); redraw(); return true;
        case InputAction::ToggleBonds:   view.show_bonds   = !view.show_bonds;   redraw(); return true;
        case InputAction::ToggleLengths: view.show_lengths = !view.show_lengths; redraw(); return true;

        case InputAction::FontInc: view.font_scale = std::min(constants::kFontScaleMax, view.font_scale + constants::kFontScaleStep); redraw(); return true;
        case InputAction::FontDec: view.font_scale = std::max(constants::kFontScaleMin, view.font_scale - constants::kFontScaleStep); redraw(); return true;

        case InputAction::AtomBigger:  settings().atom_scale = std::min(3.0, settings().atom_scale + 0.1); redraw(); return true;
        case InputAction::AtomSmaller: settings().atom_scale = std::max(0.3, settings().atom_scale - 0.1); redraw(); return true;
        case InputAction::BondThicker: settings().bond_width = std::min(6.0, settings().bond_width + 0.5); redraw(); return true;
        case InputAction::BondThinner: settings().bond_width = std::max(1.0, settings().bond_width - 0.5); redraw(); return true;
        case InputAction::OutlineThicker: settings().outline_width = std::min(5.0, settings().outline_width + 0.25); redraw(); return true;
        case InputAction::OutlineThinner: settings().outline_width = std::max(0.0, settings().outline_width - 0.25); redraw(); return true;

        case InputAction::GrowSelection:   { auto s = grow_selection(mol, get_selection(),  1); set_selection(s); on_selection_changed(); return true; }
        case InputAction::ShrinkSelection: { auto s = grow_selection(mol, get_selection(), -1); set_selection(s); on_selection_changed(); return true; }

        case InputAction::CopySelection:  copy_selection(); return true;
        case InputAction::PasteSelection: paste_selection(); return true;

        case InputAction::NudgePlus:  if (nudge_geometry(get_selection(),  1.0)) redraw(); return true;
        case InputAction::NudgeMinus: if (nudge_geometry(get_selection(), -1.0)) redraw(); return true;

        // Read-mode frame keys reuse the :n/:p bodies (incl. file crossing).
        // Manual stepping pauses playback first (media-player convention).
        case InputAction::NextFrame:
            if (opt.running) { set_warning(kOptRunningWarn); return true; }
            stop_play();
            cmd_next(Command{CmdType::NEXT, {}, {}});
            return true;
        case InputAction::PrevFrame:
            if (opt.running) { set_warning(kOptRunningWarn); return true; }
            stop_play();
            cmd_prev(Command{CmdType::PREV, {}, {}});
            return true;
        case InputAction::TogglePlay:     toggle_play(); return true;
        case InputAction::PlayFaster:     play_speed(1); return true;
        case InputAction::PlaySlower:     play_speed(-1); return true;
        case InputAction::ToggleReadMode: toggle_read_mode(); return true;

        case InputAction::DumpXyz:
            std::cout << mol.size() << "\n" << filepath << "\n";
            for (const auto& at : mol.atoms)
                std::cout << at.symbol << "    " << at.x << "    " << at.y << "    " << at.z << "\n";
            std::cout << std::flush;
            set_status("XYZ printed to stdout");
            return true;

        case InputAction::NoAction:
            return false;
    }
    return false;
}

void AppHost::auto_pick_expendable_h() {
    expendable_h.reset();
    if (hot_atom && *hot_atom < fragment.size() && fragment.atoms[*hot_atom].Z != 1) {
        for (int nb : fragment.adj[*hot_atom]) {
            if (fragment.atoms[nb].Z == 1 && fragment.adj[nb].size() == 1) {
                expendable_h = nb;
                break;
            }
        }
    }
}

void AppHost::auto_pick_expendable_heavy() {
    expendable_h.reset();
    if (hot_atom && *hot_atom < fragment.size()) {
        for (int nb : fragment.adj[*hot_atom]) {
            if (fragment.atoms[nb].Z != 1 && fragment.adj[nb].size() == 1) {
                expendable_h = nb;
                break;
            }
        }
    }
}

std::string AppHost::format_geometry(const std::vector<int>& sel) const {
    char buf[128];
    if (sel.size() == 1) {
        auto& a = mol.atoms[sel[0]];
        snprintf(buf, sizeof(buf), "%s%d  (%.4f, %.4f, %.4f)",
                 a.symbol.c_str(), sel[0], a.x, a.y, a.z);
    } else if (sel.size() == 2) {
        snprintf(buf, sizeof(buf), "dist(%s%d-%s%d) = %.4f A",
                 mol.atoms[sel[0]].symbol.c_str(), sel[0],
                 mol.atoms[sel[1]].symbol.c_str(), sel[1],
                 mol.distance(sel[0], sel[1]));
    } else if (sel.size() == 3) {
        snprintf(buf, sizeof(buf), "angle(%s%d-%s%d-%s%d) = %.2f deg",
                 mol.atoms[sel[0]].symbol.c_str(), sel[0],
                 mol.atoms[sel[1]].symbol.c_str(), sel[1],
                 mol.atoms[sel[2]].symbol.c_str(), sel[2],
                 mol.angle(sel[0], sel[1], sel[2]));
    } else if (sel.size() == 4) {
        snprintf(buf, sizeof(buf), "torsion(%s%d-%s%d-%s%d-%s%d) = %.2f deg",
                 mol.atoms[sel[0]].symbol.c_str(), sel[0],
                 mol.atoms[sel[1]].symbol.c_str(), sel[1],
                 mol.atoms[sel[2]].symbol.c_str(), sel[2],
                 mol.atoms[sel[3]].symbol.c_str(), sel[3],
                 mol.torsion(sel[0], sel[1], sel[2], sel[3]));
    } else {
        snprintf(buf, sizeof(buf), "%zu atoms selected", sel.size());
    }
    return buf;
}

bool AppHost::open_file(const std::string& path) {
    try {
        total_frames = count_xyz_frames(path);
        if (total_frames > 1) {
            frames = read_xyz_trajectory(path);
            frame_idx = 0;
            mol = frames[0];
        } else {
            mol = read_xyz(path);
            frames.clear();
            frame_idx.reset();
            total_frames = 1;
        }
        filepath = path;
        history.clear();
        last_merge_start.reset();
        last_merge_end.reset();
        on_frame_changed();
        update_title();
        char buf[128];
        if (frame_idx)
            snprintf(buf, sizeof(buf), "%d atoms, frame 1/%d, %s", mol.size(), total_frames, path.c_str());
        else
            snprintf(buf, sizeof(buf), "%d atoms, %s", mol.size(), path.c_str());
        set_status(buf);
        // Trajectories open straight into read mode (no-op when crossing files in it).
        if (total_frames > 1) enter_read_mode();
        return true;
    } catch (const std::exception& e) {
        set_warning(e.what());
        return false;
    }
}

void AppHost::save_file(const std::string& path) {
    if (total_frames > 1 && path == filepath) {
        if (!confirm_overwrite_multiframe()) {
            set_warning("Multi-frame file - use :w <newfile> to save single frame");
            return;
        }
    }
    try {
        write_xyz(mol, path);
        filepath = path;
        mol.modified = false;
        update_title();
        set_status("Written: " + path);
    } catch (const std::exception& e) {
        set_warning(e.what());
    }
}

void AppHost::pick_frag_hot_atom(int clicked) {
    if (fragment.empty() || clicked < 0 || clicked >= fragment.size()) return;

    if (hot_atom && clicked == *hot_atom) {
        // Re-click the current hot atom: cycle which neighbour is expendable
        // (terminal H first, then heavy terminals).
        cycle_expendable_any();
    } else {
        // New selection: the clicked atom becomes the hot (attachment) atom, exactly
        // like ":h <idx>". This lets ANY atom - including a terminal such as a carbonyl
        // O or a halide leaving group - be picked as hot by mouse (issue #16). To
        // "attach via a parent and drop this H", click the parent atom and re-click to
        // cycle the expendable H, rather than relying on a terminal-click special case.
        hot_atom = clicked;
        auto_pick_expendable_h();
    }
}

void AppHost::cycle_expendable_h() {
    if (!hot_atom || *hot_atom >= fragment.size()) return;
    std::vector<int> term_h;
    for (int nb : fragment.adj[*hot_atom])
        if (fragment.atoms[nb].Z == 1 && fragment.adj[nb].size() == 1)
            term_h.push_back(nb);
    if (term_h.empty()) return;
    int cur = -1;
    for (int i = 0; i < static_cast<int>(term_h.size()); ++i)
        if (expendable_h && term_h[i] == *expendable_h) { cur = i; break; }
    expendable_h = term_h[(cur + 1) % term_h.size()];
}

void AppHost::cycle_expendable_any() {
    if (!hot_atom || *hot_atom >= fragment.size()) return;
    // Collect terminals: H atoms first, then heavy atoms
    std::vector<int> terminals;
    for (int nb : fragment.adj[*hot_atom])
        if (fragment.adj[nb].size() == 1 && fragment.atoms[nb].Z == 1)
            terminals.push_back(nb);
    for (int nb : fragment.adj[*hot_atom])
        if (fragment.adj[nb].size() == 1 && fragment.atoms[nb].Z != 1)
            terminals.push_back(nb);
    if (terminals.empty()) return;
    int cur = -1;
    for (int i = 0; i < static_cast<int>(terminals.size()); ++i)
        if (expendable_h && terminals[i] == *expendable_h) { cur = i; break; }
    expendable_h = terminals[(cur + 1) % terminals.size()];
}

void AppHost::cycle_expendable_heavy() {
    if (!hot_atom || *hot_atom >= fragment.size()) return;
    std::vector<int> terminals;
    for (int nb : fragment.adj[*hot_atom])
        if (fragment.adj[nb].size() == 1 && fragment.atoms[nb].Z != 1)
            terminals.push_back(nb);
    if (terminals.empty()) return;
    int cur = -1;
    for (int i = 0; i < static_cast<int>(terminals.size()); ++i)
        if (expendable_h && terminals[i] == *expendable_h) { cur = i; break; }
    expendable_h = terminals[(cur + 1) % terminals.size()];
}

void AppHost::handle_opt_tick() {
    if (opt.apply_preview(mol, filepath)) redraw();

    auto result = opt.finish(mol, filepath, history);
    switch (result) {
        case OptState::FinishResult::OK:
            set_status(opt.status_prefix + " complete");
            update_title();
            redraw();
            break;
        case OptState::FinishResult::CANCELLED:
            set_status("Optimization cancelled");
            redraw();
            break;
        case OptState::FinishResult::FAILED: {
            std::string summary = opt.last_error_detail;
            size_t nl = summary.find('\n');
            if (nl != std::string::npos) summary = summary.substr(0, nl);
            if (summary.size() > 110) summary = summary.substr(0, 107) + "...";
            set_warning(summary + " (:err for details)");
            redraw();
            break;
        }
        case OptState::FinishResult::NOT_READY:
            break;
    }
}

bool AppHost::set_geometry(const std::vector<int>& sel, double value) {
    if (!edits_allowed()) return false;
    if (!nudge_active_) { push_undo(); nudge_active_ = true; }  // one undo per drag, like nudge
    EditResult r;
    if (sel.size() == 2)      r = mol.set_distance(sel[0], sel[1], value);
    else if (sel.size() == 3) r = mol.set_angle(sel[0], sel[1], sel[2], value);
    else if (sel.size() == 4) r = mol.set_torsion(sel[0], sel[1], sel[2], sel[3], value);
    else return false;
    if (!r.ok) { set_warning(r.msg); return false; }
    update_title();
    set_status(format_geometry(sel));
    redraw();
    return true;
}

bool AppHost::nudge_geometry(const std::vector<int>& sel, double sign) {
    if (!edits_allowed()) return false;
    if (!nudge_active_) { push_undo(); nudge_active_ = true; }
    if (sel.size() == 2) {
        double v = mol.distance(sel[0], sel[1]) + sign * constants::kDistNudge;
        if (v > constants::kMinDist) {
            auto r = mol.set_distance(sel[0], sel[1], v);
            if (r.ok) { update_title(); set_status(format_geometry(sel)); return true; }
            else { set_warning(r.msg); }
        }
    } else if (sel.size() == 3) {
        double v = mol.angle(sel[0], sel[1], sel[2]) + sign * constants::kAngleNudge;
        v = std::clamp(v, constants::kAngleClampMin, constants::kAngleClampMax);
        auto r = mol.set_angle(sel[0], sel[1], sel[2], v);
        if (r.ok) { update_title(); set_status(format_geometry(sel)); return true; }
        else { set_warning(r.msg); }
    } else if (sel.size() == 4) {
        double v = mol.torsion(sel[0], sel[1], sel[2], sel[3]) + sign * constants::kAngleNudge;
        auto r = mol.set_torsion(sel[0], sel[1], sel[2], sel[3], v);
        if (r.ok) { update_title(); set_status(format_geometry(sel)); return true; }
        else { set_warning(r.msg); }
    }
    return false;
}

std::string AppHost::finish_merge(const MergeResult& r) {
    merge_pending = false;
    add_pending = false;
    last_merge_start = r.new_bond_start;
    last_merge_end = r.new_bond_end;
    std::vector<int> new_sel;
    for (int i = r.new_bond_start; i <= r.new_bond_end; ++i)
        new_sel.push_back(i);
    set_selection(new_sel);
    redraw(); update_title();
    char buf[64];
    snprintf(buf, sizeof(buf), "Merged: %d new atoms", r.new_bond_end - r.new_bond_start + 1);
    return std::string(buf);
}

AppHost::ClickResult AppHost::handle_atom_click(int picked_idx, int viewport_x, int viewport_y) {
    if (add_pending && viewport_x >= 0 && viewport_y >= 0) {
        if (!edits_allowed()) return {};
        int viewport_w, viewport_h;
        viewport_size(viewport_w, viewport_h);
        ViewState& view = get_view();
        if (std::abs(view.zoom) < 1e-12) return {};

        Vec3 on_plane{
            (viewport_x - (viewport_w / 2.0 + view.pan_x)) / view.zoom,
            -(viewport_y - (viewport_h / 2.0 + view.pan_y)) / view.zoom,
            0.0
        };
        // Rotation is orthonormal, so its transpose maps view coordinates to world.
        Vec3 offset{
            view.rotation(0, 0) * on_plane.x + view.rotation(1, 0) * on_plane.y,
            view.rotation(0, 1) * on_plane.x + view.rotation(1, 1) * on_plane.y,
            view.rotation(0, 2) * on_plane.x + view.rotation(1, 2) * on_plane.y
        };
        Vec3 position{view.center_x + offset.x, view.center_y + offset.y, view.center_z + offset.z};
        const Vec3 old_center{view.center_x, view.center_y, view.center_z};
        const bool was_empty = mol.empty();
        push_undo();
        auto result = add_fragment(mol, fragment, position);
        if (!result.ok) { set_warning(result.msg); return {}; }
        add_pending = false;
        finish_add(result, was_empty, old_center);
        on_fragment_changed();
        return {ClickAction::ADDED, "Added disconnected fragment"};
    }

    // Empty canvas + fragment loaded: place fragment as starting molecule
    if (mol.empty() && !fragment.empty()) {
        if (!edits_allowed()) return {};
        push_undo();
        mol = fragment;
        merge_pending = false;
        add_pending = false;
        on_frame_changed();
        redraw(); update_title();
        return {ClickAction::PLACED, "Placed fragment"};
    }

    // Swap mode: click an atom to change its element in place. Stays armed.
    if (swap_pending && picked_idx >= 0 && swap_element > 0) {
        if (!edits_allowed()) return {};
        if (picked_idx >= mol.size()) return {};
        push_undo();
        mol.atoms[picked_idx].Z = swap_element;
        mol.atoms[picked_idx].symbol = element_symbol(swap_element);
        mol.modified = true;
        redraw(); update_title();
        return {ClickAction::MERGED,
                "Swapped atom " + std::to_string(picked_idx) + " -> " + element_symbol(swap_element)};
    }

    // Auto-merge: click atom to merge
    if (merge_pending && picked_idx >= 0) {
        if (!edits_allowed()) return {};
        if (fragment.empty()) { merge_pending = false; return {ClickAction::NONE, "No fragment loaded"}; }
        push_undo();
        auto result = merge_fragment(mol, fragment, picked_idx,
                                      hot_atom.value_or(0), expendable_h.value_or(-1));
        if (!result.ok) {
            set_warning(result.msg);
            return {};
        }
        return {ClickAction::MERGED, finish_merge(result)};
    }

    return {ClickAction::SELECTION_CHANGED, ""};
}

// --- OPT argument parsing ---

static bool is_edit_command(const Command& cmd) {
    return (cmd.type == CmdType::DIST && cmd.args.size() >= 3) ||
           (cmd.type == CmdType::ANGLE && cmd.args.size() >= 4) ||
           (cmd.type == CmdType::TORSION && cmd.args.size() >= 5) ||
           cmd.type == CmdType::DELETE || cmd.type == CmdType::BOND ||
           cmd.type == CmdType::ADD_ATOM || cmd.type == CmdType::ADD_H ||
           cmd.type == CmdType::DEL_H || cmd.type == CmdType::CHANGE ||
           cmd.type == CmdType::INVERT || cmd.type == CmdType::MIRROR ||
           cmd.type == CmdType::REDETECT ||
           (cmd.type == CmdType::ADD_FRAGMENT && cmd.args.size() == 3);
}

// Default-deny so future edit commands stay gated automatically.
static bool read_mode_allows(const Command& cmd) {
    switch (cmd.type) {
        case CmdType::NEXT: case CmdType::PREV: case CmdType::JUMP:
        case CmdType::WRITE: case CmdType::QUIT: case CmdType::EDIT:
        case CmdType::HELP: case CmdType::SELECT:
        case CmdType::READ: case CmdType::SIDEBAR: case CmdType::PLAY:
            return true;
        case CmdType::DIST: case CmdType::ANGLE: case CmdType::TORSION:
            return !is_edit_command(cmd);  // query form only (no set value)
        default:
            return false;
    }
}

// Commands usable while an optimization runs.
static bool opt_allows(const Command& cmd) {
    return cmd.type == CmdType::HELP || cmd.type == CmdType::QUIT ||
           cmd.type == CmdType::SIDEBAR;
}

struct OptArgs {
    bool all = false;
    XtbMethod method = XtbMethod::GFNFF;
    int charge = 0, mult = 0;  // multiplicity 0 = infer from electron parity
    int threads = 0;  // 0 = use configured default (settings().opt_threads)
    std::string level = "loose";
    bool error = false;
};

static OptArgs parse_opt_args(const std::vector<std::string>& args) {
    OptArgs r;
    for (std::string tok : args) {
        std::transform(tok.begin(), tok.end(), tok.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (tok == "all") r.all = true;
        else if (tok == "gfn2" || tok == "gfn2-xtb") r.method = XtbMethod::GFN2;
        else if (tok == "gxtb" || tok == "g-xtb") r.method = XtbMethod::GXTB;
        else if (tok == "gfnff") r.method = XtbMethod::GFNFF;
        else if (tok.substr(0, 2) == "c=" || tok.substr(0, 5) == "chrg=") {
            if (!parse_int_strict(tok.substr(tok.find('=') + 1), r.charge)) {
                r.error = true; return r;
            }
        } else if (tok.substr(0, 2) == "m=" || tok.substr(0, 5) == "mult=") {
            if (!parse_int_strict(tok.substr(tok.find('=') + 1), r.mult) || r.mult < 1) {
                r.error = true; return r;
            }
        } else if (tok.substr(0, 2) == "n=" || tok.substr(0, 3) == "np=" ||
                   tok.substr(0, 6) == "cores=") {
            try { r.threads = std::stoi(tok.substr(tok.find('=') + 1)); }
            catch (...) { r.error = true; return r; }
            if (r.threads < 1) { r.error = true; return r; }
        } else if (tok.substr(0, 2) == "l=" || tok.substr(0, 6) == "level=") {
            std::string lv = tok.substr(tok.find('=') + 1);
            if (lv == "crude" || lv == "sloppy" || lv == "loose" || lv == "lax" ||
                lv == "normal" || lv == "tight" || lv == "vtight" || lv == "extreme")
                r.level = lv;
            else { r.error = true; return r; }
        } else { r.error = true; return r; }
    }
    return r;
}

// --- Command execution ---

std::vector<int> AppHost::resolve_targets(const Command& cmd, int skip_args) {
    std::vector<int> from_args;
    for (int i = skip_args; i < static_cast<int>(cmd.args.size()); ++i)
        if (is_int(cmd.args[i])) from_args.push_back(std::stoi(cmd.args[i]));
    return from_args.empty() ? get_selection() : from_args;
}

void AppHost::execute_command(const std::string& cmd_str) {
    try {

    std::string input = cmd_str;
    input.erase(0, input.find_first_not_of(" \t"));
    if (!input.empty() && input[0] == ':') input = input.substr(1);

    std::string trimmed = input;
    while (!trimmed.empty() && (trimmed.back() == ' ' || trimmed.back() == '\t'))
        trimmed.pop_back();

    // Bare ':' is a shorthand for :help.
    if (trimmed.empty()) { set_status(command_summary()); on_help(); return; }

    // :err — show last optimization error
    if (trimmed == "err" || trimmed == "error") {
        if (opt.last_error_detail.empty()) set_warning("No detailed error available");
        else set_status("Error: " + opt.last_error_detail.substr(0, 120));
        return;
    }

    auto cmd = parse_command(input);
    if (!cmd.error.empty()) { set_warning(cmd.error); return; }

    if (opt.running && !opt_allows(cmd)) {
        set_warning(kOptRunningWarn);
        return;
    }

    if (in_read_mode() && !read_mode_allows(cmd)) {
        set_warning(kReadOnlyWarn);
        return;
    }

    if (is_edit_command(cmd)) push_undo();

    switch (cmd.type) {
        case CmdType::QUIT:    cmd_quit(cmd); break;
        case CmdType::WRITE:   cmd_write(cmd); break;
        case CmdType::EDIT:    cmd_edit(cmd); break;
        case CmdType::DIST:    cmd_dist(cmd); break;
        case CmdType::ANGLE:   cmd_angle(cmd); break;
        case CmdType::TORSION: cmd_torsion(cmd); break;
        case CmdType::DELETE:  cmd_delete(cmd); break;
        case CmdType::BOND:    cmd_bond(cmd); break;
        case CmdType::ADD_ATOM: cmd_add_atom(cmd); break;
        case CmdType::ADD_H:   cmd_add_h(cmd); break;
        case CmdType::DEL_H:   cmd_del_h(cmd); break;
        case CmdType::CHANGE:  cmd_change(cmd); break;
        case CmdType::HOT:     cmd_hot(cmd); break;
        case CmdType::HOT_DEL: cmd_hot_del(cmd); break;
        case CmdType::MERGE:   cmd_merge(cmd); break;
        case CmdType::ADD_FRAGMENT: cmd_add_fragment(cmd); break;
        case CmdType::SMILES:  cmd_smiles(cmd); break;
        case CmdType::FRAG:    cmd_frag(cmd); break;
        case CmdType::INVERT:  cmd_invert(cmd); break;
        case CmdType::MIRROR:  cmd_mirror(cmd); break;
        case CmdType::SELECT:  cmd_select(cmd); break;
        case CmdType::NEXT:    cmd_next(cmd); break;
        case CmdType::PREV:    cmd_prev(cmd); break;
        case CmdType::JUMP:    cmd_jump(cmd); break;
        case CmdType::REDETECT: cmd_redetect(cmd); break;
        case CmdType::OPT:     cmd_opt(cmd); break;
        case CmdType::READ:    toggle_read_mode(); break;
        case CmdType::SIDEBAR: set_sidebar_visible(!sidebar_visible); break;
        case CmdType::PLAY:    cmd_play(cmd); break;
        case CmdType::HELP:
            set_status(command_summary());
            on_help();
            break;
        default:
            set_warning("Not implemented");
            break;
    }

    } catch (const std::exception& e) { set_warning(e.what()); }
}

// --- Per-command handlers ---

void AppHost::cmd_quit(const Command& cmd) {
    bool force = (!cmd.args.empty() && cmd.args[0] == "!");
    bool save_quit = (!cmd.args.empty() && cmd.args[0] == "wq");
    if (save_quit && !filepath.empty()) save_file(filepath);
    if (!force && !save_quit && mol.modified) {
        set_warning("Unsaved changes. Use :q! or :wq");
        return;
    }
    quit();
}

void AppHost::cmd_write(const Command& cmd) {
    if (!cmd.args.empty()) save_file(cmd.args[0]);
    else if (!filepath.empty()) save_file(filepath);
    else set_warning("No filename. Use :w <filename>");
}

void AppHost::cmd_edit(const Command& cmd) {
    std::vector<std::string> files;
    for (const auto& arg : cmd.args) {
        auto m = expand_xyz_glob(arg);
        if (m.empty()) { set_warning("No .xyz match: " + arg); return; }
        files.insert(files.end(), m.begin(), m.end());
    }
    if (files.size() == 1) {
        if (open_file(files[0])) {
            // Keep :n/:p in step when the file is already in the working set.
            for (size_t i = 0; i < input_files.size(); ++i)
                if (input_files[i] == files[0]) { file_idx = static_cast<int>(i); break; }
        }
        return;
    }
    if (!open_file(files[0])) return;
    input_files = std::move(files);
    file_idx = 0;
    // Several files to flip through start read-only, like the CLI (:n/:p cross them).
    enter_read_mode();
    set_status(std::to_string(input_files.size()) +
               " files - Enter/Bksp or :n/:p to flip, i to edit");
}

void AppHost::cmd_dist(const Command& cmd) {
    int i, j;
    if (!parse_int_strict(cmd.args[0], i) || !parse_int_strict(cmd.args[1], j)) {
        set_warning("Invalid atom index"); return;
    }
    if (cmd.args.size() == 3) {
        auto r = mol.set_distance(i, j, std::stod(cmd.args[2]));
        if (!r.ok) { set_warning(r.msg); }
        else { update_title(); }
    }
    set_selection({i, j});
    set_status(format_geometry({i, j}));
    redraw();
}

void AppHost::cmd_angle(const Command& cmd) {
    int i, j, k;
    if (!parse_int_strict(cmd.args[0], i) || !parse_int_strict(cmd.args[1], j) ||
        !parse_int_strict(cmd.args[2], k)) {
        set_warning("Invalid atom index"); return;
    }
    if (cmd.args.size() == 4) {
        auto r = mol.set_angle(i, j, k, std::stod(cmd.args[3]));
        if (!r.ok) { set_warning(r.msg); }
        else { update_title(); }
    }
    set_selection({i, j, k});
    set_status(format_geometry({i, j, k}));
    redraw();
}

void AppHost::cmd_torsion(const Command& cmd) {
    int i, j, k, l;
    if (!parse_int_strict(cmd.args[0], i) || !parse_int_strict(cmd.args[1], j) ||
        !parse_int_strict(cmd.args[2], k) || !parse_int_strict(cmd.args[3], l)) {
        set_warning("Invalid atom index"); return;
    }
    if (cmd.args.size() == 5) {
        auto r = mol.set_torsion(i, j, k, l, std::stod(cmd.args[4]));
        if (!r.ok) { set_warning(r.msg); }
        else { update_title(); }
    }
    set_selection({i, j, k, l});
    set_status(format_geometry({i, j, k, l}));
    redraw();
}

void AppHost::cmd_delete(const Command& cmd) {
    std::vector<int> to_delete;
    if (!cmd.args.empty() && cmd.args[0] == "*") {
        for (int i = 0; i < mol.size(); ++i) to_delete.push_back(i);
    } else {
        to_delete = resolve_targets(cmd);
    }
    if (to_delete.empty()) { set_warning("No atoms selected"); return; }
    std::sort(to_delete.rbegin(), to_delete.rend());
    for (int idx : to_delete) mol.remove_atom(idx);
    clear_selection();
    redraw();
    update_title();
    char buf[64];
    snprintf(buf, sizeof(buf), "Deleted %zu atom(s)", to_delete.size());
    set_status(buf);
}

void AppHost::cmd_bond(const Command& cmd) {
    // :b i *  — clear every bond on atom i, or restore the last cleared set (toggle).
    if (cmd.args.size() == 2 && cmd.args[1] == "*") {
        int i;
        if (!parse_int_strict(cmd.args[0], i) || i < 0 || i >= mol.size()) {
            set_warning("Invalid atom index"); return;
        }
        std::vector<int> neigh = mol.adj[i];
        if (!neigh.empty()) {
            for (int n : neigh) mol.remove_bond(i, n);
            unbonded_atom_ = i;
            unbonded_neighbors_ = neigh;
            set_status("Cleared " + std::to_string(neigh.size()) + " bonds on atom " + std::to_string(i));
        } else if (unbonded_atom_ == i && !unbonded_neighbors_.empty()) {
            for (int n : unbonded_neighbors_) if (n >= 0 && n < mol.size()) mol.add_bond(i, n);
            unbonded_neighbors_.clear();
            unbonded_atom_ = -1;
            set_status("Restored bonds on atom " + std::to_string(i));
        } else {
            set_status("Atom " + std::to_string(i) + " has no bonds");
        }
        redraw();
        update_title();
        return;
    }

    int i, j;
    if (cmd.args.size() == 2) {
        if (!parse_int_strict(cmd.args[0], i) || !parse_int_strict(cmd.args[1], j)) {
            set_warning("Invalid atom index"); return;
        }
    } else {
        auto sel = get_selection();
        if (sel.size() != 2) { set_warning("Select exactly 2 atoms, or :b i j"); return; }
        i = sel[0]; j = sel[1];
    }
    if (mol.has_bond(i, j)) { mol.remove_bond(i, j); set_status("Bond removed"); }
    else { mol.add_bond(i, j); set_status("Bond added"); }
    redraw();
    update_title();
}

void AppHost::cmd_redetect(const Command& cmd) {
    (void)cmd;
    mol.detect_bonds();  // rebuild the bond graph from geometry (VDW thresholds)
    redraw();
    update_title();
    set_status("Bonds re-detected");
}

void AppHost::cmd_add_atom(const Command& cmd) {
    std::string sym = cmd.args[0];
    int Z = element_number(sym);
    if (Z == 0) { set_warning("Unknown element: " + sym); return; }
    try {
        std::string smi = "[" + sym;
        int val = standard_valence(Z);
        if (val > 0) smi += "H" + std::to_string(val);
        smi += "]";
#ifdef HAS_RDKIT
        fragment = smiles_to_mol(smi);
#else
        fragment = Molecule{};
        fragment.add_atom(Z, 0, 0, 0);
        for (int hh = 0; hh < standard_valence(Z); ++hh)
            add_hydrogens_geom(fragment, {0});
#endif
        hot_atom = 0;
        for (int i = 0; i < fragment.size(); ++i)
            if (fragment.atoms[i].Z == Z) { hot_atom = i; break; }
        auto_pick_expendable_h();
        add_pending = false;
        swap_pending = false;

        if (cmd.args.size() >= 2) {
            int bond_to;
            if (!parse_int_strict(cmd.args[1], bond_to) || bond_to < 0 || bond_to >= mol.size()) {
                set_warning("Invalid atom index"); return;
            }
            push_undo();
            auto r = merge_fragment(mol, fragment, bond_to, hot_atom.value_or(0), expendable_h.value_or(-1));
            if (!r.ok) { set_warning(r.msg); }
            else {
                last_merge_start = r.new_bond_start;
                last_merge_end = r.new_bond_end;
                redraw(); update_title();
                set_status("Added " + sym);
            }
        } else if (mol.empty()) {
            merge_pending = true;
            clear_selection();
            set_status("Fragment loaded - :m to place");
        } else {
            merge_pending = true;
            clear_selection();
            set_status("Click atom to replace with " + sym + " (Esc to cancel)");
        }
        on_fragment_loaded();
    } catch (const std::exception& e) { set_warning(e.what()); }
}

void AppHost::cmd_add_h(const Command& cmd) {
    auto targets = resolve_targets(cmd);
    if (targets.empty()) { set_warning("Select atom(s) or give indices"); return; }
    int added = add_hydrogens_geom(mol, targets);
    redraw(); update_title();
    char buf[32]; snprintf(buf, sizeof(buf), ":ah - added %d H", added);
    set_status(buf);
}

void AppHost::cmd_del_h(const Command& cmd) {
    auto targets = resolve_targets(cmd);
    if (targets.empty()) { set_warning("Select atom(s) or give indices"); return; }
    int removed = 0;
    std::vector<int> parents;
    for (int idx : targets) {
        if (idx < 0 || idx >= mol.size()) continue;
        int target = idx;
        if (mol.atoms[idx].Z == 1 && !mol.adj[idx].empty()) target = mol.adj[idx][0];
        for (int nb : mol.adj[target]) {
            if (mol.atoms[nb].Z == 1 && mol.adj[nb].size() == 1) {
                mol.remove_atom(nb);
                if (target > nb) target--;
                parents.push_back(target);
                removed++;
                break;
            }
        }
    }
    redistribute_hydrogens(mol, parents);
    clear_selection(); redraw(); update_title();
    char buf[32]; snprintf(buf, sizeof(buf), ":dh - removed %d H", removed);
    set_status(buf);
}

void AppHost::cmd_change(const Command& cmd) {
    std::string sym = cmd.args[0];
    int Z = element_number(sym);
    if (Z == 0) { set_warning("Unknown element: " + sym); return; }
    auto targets = resolve_targets(cmd, 1);

    // No target (no selection / no index): arm swap mode - click atoms to change
    // them to this element. swap_preview() then shows a single atom of it.
    if (targets.empty()) {
        swap_element = Z;
        swap_pending = true;
        merge_pending = false;
        add_pending = false;
        on_fragment_changed();
        set_status("Swap mode: click atoms to change to " + sym + " (Esc to exit)");
        return;
    }

    // Immediate in-place swap of the given/selected atoms.
    for (int idx : targets) {
        if (idx >= 0 && idx < mol.size()) {
            mol.atoms[idx].Z = Z;
            mol.atoms[idx].symbol = element_symbol(Z);
        }
    }
    mol.modified = true;
    redraw(); update_title();
    set_status(":swap " + sym);
}

Molecule AppHost::swap_preview() const {
    Molecule m;
    if (swap_element > 0) m.add_atom(swap_element, 0.0, 0.0, 0.0);
    return m;
}

void AppHost::cmd_hot(const Command& cmd) {
    if (fragment.empty()) { set_warning("No fragment loaded"); return; }
    if (cmd.args.empty()) {
        if (!hot_atom || *hot_atom >= fragment.size()) { set_warning("No hot atom set"); return; }
        cycle_expendable_h();
    } else {
        int idx;
        if (!parse_int_strict(cmd.args[0], idx) || idx < 0 || idx >= fragment.size()) {
            set_warning("Invalid fragment atom index"); return;
        }
        hot_atom = idx;
        auto_pick_expendable_h();
    }
    merge_pending = true;
    add_pending = false;
    swap_pending = false;
    clear_selection();
    on_fragment_changed();
    char buf[80];
    if (expendable_h)
        snprintf(buf, sizeof(buf), "Hot: %s%d, removes %s%d - :h to cycle, :m to merge",
                 fragment.atoms[*hot_atom].symbol.c_str(), *hot_atom,
                 fragment.atoms[*expendable_h].symbol.c_str(), *expendable_h);
    else
        snprintf(buf, sizeof(buf), "Hot: %s%d - :m to merge",
                 fragment.atoms[*hot_atom].symbol.c_str(), *hot_atom);
    set_status(buf);
}

void AppHost::cmd_hot_del(const Command& cmd) {
    if (fragment.empty()) { set_warning("No fragment loaded"); return; }
    if (cmd.args.empty()) {
        if (!hot_atom || *hot_atom >= fragment.size()) { set_warning("No hot atom set"); return; }
        cycle_expendable_heavy();
    } else {
        int idx;
        if (!parse_int_strict(cmd.args[0], idx) || idx < 0 || idx >= fragment.size()) {
            set_warning("Invalid fragment atom index"); return;
        }
        hot_atom = idx;
        auto_pick_expendable_heavy();
    }
    merge_pending = true;
    add_pending = false;
    swap_pending = false;
    clear_selection();
    on_fragment_changed();
    char buf[80];
    if (expendable_h)
        snprintf(buf, sizeof(buf), "Hot: %s%d, removes %s%d - :hh to cycle, :m to merge",
                 fragment.atoms[*hot_atom].symbol.c_str(), *hot_atom,
                 fragment.atoms[*expendable_h].symbol.c_str(), *expendable_h);
    else
        snprintf(buf, sizeof(buf), "Hot: %s%d - no heavy terminals",
                 fragment.atoms[*hot_atom].symbol.c_str(), *hot_atom);
    set_status(buf);
}

void AppHost::cmd_merge(const Command& cmd) {
    if (fragment.empty()) { set_warning("No fragment loaded. Use :smi or :atom first"); return; }
    add_pending = false;
    swap_pending = false;
    if (cmd.args.empty() && !mol.empty()) { set_warning("Usage: :m i"); return; }
    if (mol.empty()) {
        push_undo();
        mol = fragment;
        merge_pending = false;
        add_pending = false;
        on_frame_changed();
        redraw(); update_title();
        set_status("Placed fragment");
        return;
    }
    int target = -1;
    if (!cmd.args.empty()) {
        if (!parse_int_strict(cmd.args[0], target)) { set_warning("Invalid atom index"); return; }
    } else { auto sel = get_selection(); if (!sel.empty()) target = sel[0]; }
    if (target < 0 || target >= mol.size()) { set_warning("Invalid target atom index"); return; }
    push_undo();
    auto r = merge_fragment(mol, fragment, target, hot_atom.value_or(0), expendable_h.value_or(-1));
    if (!r.ok) { set_warning(r.msg); return; }
    set_status(finish_merge(r));
}

void AppHost::cmd_add_fragment(const Command& cmd) {
    if (fragment.empty()) { set_warning("No fragment loaded. Use :smi or :atom first"); return; }
    if (cmd.args.empty()) {
        add_pending = true;
        merge_pending = false;
        swap_pending = false;
        clear_selection();
        on_fragment_changed();
        set_status("Add mode - click the main view to place the fragment");
        return;
    }

    const Vec3 old_center{get_view().center_x, get_view().center_y, get_view().center_z};
    const bool was_empty = mol.empty();
    Vec3 position{std::stod(cmd.args[0]), std::stod(cmd.args[1]), std::stod(cmd.args[2])};
    auto result = add_fragment(mol, fragment, position);
    if (!result.ok) { set_warning(result.msg); return; }
    add_pending = false;
    merge_pending = false;
    swap_pending = false;
    finish_add(result, was_empty, old_center);
    on_fragment_changed();
    set_status("Added fragment at " + cmd.args[0] + " " + cmd.args[1] + " " + cmd.args[2]);
}

void AppHost::finish_add(const AddResult& result, bool was_empty, const Vec3& old_center) {
    ViewState& view = get_view();
    if (was_empty) {
        on_frame_changed();
    } else {
        double cx, cy, cz;
        mol.centroid(cx, cy, cz);
        Vec3 center_shift = view.rotation * Vec3{cx - old_center.x, cy - old_center.y, cz - old_center.z};
        view.pan_x += center_shift.x * view.zoom;
        view.pan_y -= center_shift.y * view.zoom;
        view.center_x = cx;
        view.center_y = cy;
        view.center_z = cz;
        do_redraw();
    }
    std::vector<int> added;
    for (int i = result.first_atom; i <= result.last_atom; ++i) added.push_back(i);
    set_selection(added);
    update_title();
}

void AppHost::cmd_smiles(const Command& cmd) {
#ifndef HAS_RDKIT
    (void)cmd;
    set_warning("No RDKit - :smi unavailable. Use XYZ fragments.");
#else
    if (cmd.args.empty()) {
        // No args: convert current molecule to SMILES
        if (mol.empty()) { set_warning("No molecule loaded"); return; }
        try {
            std::string smi = mol_to_smiles(mol);
            std::printf("Current structure SMILES: %s\n", smi.c_str());
            set_status(smi);
        } catch (const std::exception& e) { set_warning(e.what()); }
        return;
    }
    std::string smi;
    for (auto& a : cmd.args) smi += a;
    try {
        fragment = smiles_to_mol(smi);
        hot_atom = 0;
        for (int i = 0; i < fragment.size(); ++i)
            if (fragment.atoms[i].Z != 1) { hot_atom = i; break; }
        auto_pick_expendable_h();
        merge_pending = true;
        add_pending = false;
        swap_pending = false;
        on_fragment_loaded();
        clear_selection();
        char buf[64];
        snprintf(buf, sizeof(buf), "%d atoms - click target to merge", fragment.size());
        set_status(buf);
    } catch (const std::exception& e) { set_warning(e.what()); }
#endif
}

void AppHost::cmd_frag(const Command& cmd) {
    if (cmd.args.empty() || cmd.args[0] == "help") {
        fragment = Molecule{};
        merge_pending = false;
        add_pending = false;
        swap_pending = false;
        hot_atom.reset(); expendable_h.reset();
        show_frag_list = true;
        on_fragment_loaded();
        set_status(":f name to load");
    } else if (cmd.args[0] == "clear") {
        fragment = Molecule{};
        merge_pending = false;
        add_pending = false;
        swap_pending = false;
        hot_atom.reset(); expendable_h.reset();
        show_frag_list = false;
        on_fragment_loaded();
        set_status("Fragment cleared");
    } else {
        std::string name = cmd.args[0];
        // If the argument looks like a file path, use it directly; otherwise resolve from fragments dir
        std::string path;
        bool is_file = (name.find('/') != std::string::npos || name.find('.') != std::string::npos);
        if (is_file)
            path = name;
        else
            path = resolve_data_dir("data/fragments") + "/" + name + ".xyz";
        try {
            fragment = load_fragment(path);
            hot_atom = 0;
            for (int i = 0; i < fragment.size(); ++i)
                if (fragment.atoms[i].Z != 1) { hot_atom = i; break; }
            expendable_h.reset();
            for (int nb : fragment.adj[*hot_atom])
                if (fragment.atoms[nb].Z == 1 && fragment.adj[nb].size() == 1)
                    { expendable_h = nb; break; }
            merge_pending = true;
            add_pending = false;
            swap_pending = false;
            show_frag_list = false;
            clear_selection();
            on_fragment_loaded();
            std::string label = is_file ? path.substr(path.find_last_of('/') + 1) : name;
            char buf[128];
            snprintf(buf, sizeof(buf), "%s - click target to merge", label.c_str());
            set_status(buf);
        } catch (const std::exception&) {
            set_warning(is_file ? "Cannot open: " + path : "Fragment not found: " + name);
        }
    }
}

void AppHost::cmd_invert(const Command& cmd) {
    int center = -1;
    if (!cmd.args.empty()) {
        if (!parse_int_strict(cmd.args[0], center)) { set_warning("Invalid atom index"); return; }
    } else { auto sel = get_selection(); if (!sel.empty()) center = sel[0]; }
    if (center < 0 || center >= mol.size()) { set_warning("Select or specify a stereocenter"); return; }
    auto& nbrs = mol.adj[center];
    if (nbrs.size() < 3) { set_warning("Not a stereocenter (< 3 bonds)"); return; }
    int na, nb_idx;
    if (cmd.args.size() == 3) {
        // Explicit neighbours: swap the groups around args[1] and args[2].
        if (!parse_int_strict(cmd.args[1], na) || !parse_int_strict(cmd.args[2], nb_idx)) {
            set_warning("Invalid atom index"); return;
        }
        if (na == nb_idx) { set_warning("The two groups must be distinct"); return; }
        auto is_neighbour = [&](int n) { return std::find(nbrs.begin(), nbrs.end(), n) != nbrs.end(); };
        if (!is_neighbour(na) || !is_neighbour(nb_idx)) {
            set_warning("Both groups must be bonded neighbours of the centre"); return;
        }
    } else {
        struct Sub { int idx; int sz; };
        std::vector<Sub> cands;
        for (int n : nbrs)
            if (!mol.in_same_ring(center, n))
                cands.push_back({n, static_cast<int>(mol.downstream(center, n).size())});
        std::sort(cands.begin(), cands.end(), [](const Sub& a, const Sub& b) { return a.sz < b.sz; });
        if (cands.size() < 2) { set_warning("Cannot invert - need 2 non-ring substituents"); return; }
        na = cands[0].idx; nb_idx = cands[1].idx;
    }
    auto tree_a = mol.downstream(center, na), tree_b = mol.downstream(center, nb_idx);
    // If the two substituent trees overlap, the groups are joined in a ring (a path
    // links na and nb without passing the centre). Reflecting them would double-move
    // the shared atoms and tear the ring, so refuse.
    for (int idx : tree_b) {
        if (std::find(tree_a.begin(), tree_a.end(), idx) != tree_a.end()) {
            set_warning("Cannot invert: groups overlap (in a ring)"); return;
        }
    }
    Vec3 pc{mol.atoms[center].x, mol.atoms[center].y, mol.atoms[center].z};
    Vec3 pa{mol.atoms[na].x, mol.atoms[na].y, mol.atoms[na].z};
    Vec3 pb{mol.atoms[nb_idx].x, mol.atoms[nb_idx].y, mol.atoms[nb_idx].z};
    Vec3 normal = (pa - pb).normalized();
    auto reflect = [&](int idx) {
        Vec3 p{mol.atoms[idx].x, mol.atoms[idx].y, mol.atoms[idx].z};
        double proj = (p - pc).dot(normal);
        mol.atoms[idx].x -= 2 * proj * normal.x;
        mol.atoms[idx].y -= 2 * proj * normal.y;
        mol.atoms[idx].z -= 2 * proj * normal.z;
    };
    for (int idx : tree_a) reflect(idx);
    for (int idx : tree_b) reflect(idx);
    mol.modified = true;
    redraw(); update_title();
    char ibuf[64];
    snprintf(ibuf, sizeof(ibuf), ":i %d - swapped at %s%d and %s%d",
             center, mol.atoms[na].symbol.c_str(), na,
             mol.atoms[nb_idx].symbol.c_str(), nb_idx);
    set_status(ibuf);
}

void AppHost::cmd_mirror(const Command&) {
    if (mol.empty()) { set_warning("No molecule loaded"); return; }
    mol.mirror();
    redraw(); update_title();
    set_status("Mirrored the whole molecule - the enantiomer");
}

void AppHost::cmd_select(const Command& cmd) {
    if (!cmd.args.empty() && cmd.args[0] == "*") {
        std::vector<int> all;
        for (int i = 0; i < mol.size(); ++i) all.push_back(i);
        set_selection(all);
    } else if (!cmd.args.empty() && cmd.args[0] == "none") {
        set_selection({});
    } else {
        auto sel = get_selection();
        for (auto& a : cmd.args) {
            int idx;
            if (!parse_int_strict(a, idx) || idx < 0 || idx >= mol.size()) continue;
            auto it = std::find(sel.begin(), sel.end(), idx);
            if (it != sel.end()) sel.erase(it);
            else sel.push_back(idx);
        }
        set_selection(sel);
    }
    redraw();
    on_selection_changed();  // sync the geometry editor / info readout, like a click
    auto sel = get_selection();
    if (sel.empty()) set_status("Selection cleared");
    else set_status(format_geometry(sel));
}

// Show frames[target] without resetting the camera (a trajectory is watched from a
// chosen angle; open_file still resets via on_frame_changed). The selection is kept
// for the live geometry readout, minus indices a smaller frame no longer has.
void AppHost::goto_frame(int target) {
    *frame_idx = target;
    mol = frames[target];
    history.clear();
    last_merge_start.reset(); last_merge_end.reset();
    auto sel = get_selection();
    const size_t before = sel.size();
    sel = prune_selection(mol, sel);
    if (sel.size() != before) {
        set_selection(sel);
        on_selection_changed();
    }
    update_title();
    frame_status(sel);
    redraw();
}

void AppHost::frame_status() { frame_status(get_selection()); }

void AppHost::frame_status(const std::vector<int>& sel) {
    char buf[64];
    snprintf(buf, sizeof(buf), "Frame %d/%d", *frame_idx + 1, total_frames);
    std::string s = buf;
    if (!sel.empty() && sel.size() <= 4) s += "  " + format_geometry(sel);
    set_status(s);
}

// Cross a file boundary with the camera held: :n/:p browsing is frame-stepping
// across files (see goto_frame). Only fresh opens (CLI, :e) re-fit the view;
// on_frame_changed still resets, so restore the camera afterwards.
void AppHost::open_file_keep_camera(const std::string& path) {
    const ViewState saved = get_view();
    if (!open_file(path)) return;
    ViewState& v = get_view();
    v.rotation = saved.rotation;
    v.zoom = saved.zoom;
    v.pan_x = saved.pan_x;
    v.pan_y = saved.pan_y;
    redraw();
}

void AppHost::cmd_next(const Command& cmd) {
    int step = 1;
    if (!cmd.args.empty()) parse_int_strict(cmd.args[0], step);  // validated in parser; >0
    const bool has_frames = frame_idx && !frames.empty();
    const bool can_advance_frame = has_frames && *frame_idx < static_cast<int>(frames.size()) - 1;
    const bool can_advance_file = file_idx >= 0 && file_idx + 1 < static_cast<int>(input_files.size());

    if (can_advance_frame) {
        int last = static_cast<int>(frames.size()) - 1;
        goto_frame(std::min(*frame_idx + step, last));  // clamp within current file
        return;
    }
    if (can_advance_file) {
        open_file_keep_camera(input_files[++file_idx]);
        return;
    }
    if (has_frames) set_warning("Last frame");
    else if (input_files.size() > 1) set_warning("Last file");
    else set_warning("Not a multi-frame file");
}

void AppHost::cmd_prev(const Command& cmd) {
    int step = 1;
    if (!cmd.args.empty()) parse_int_strict(cmd.args[0], step);  // validated in parser; >0
    const bool has_frames = frame_idx && !frames.empty();
    const bool can_retreat_frame = has_frames && *frame_idx > 0;
    const bool can_retreat_file = file_idx > 0;

    if (can_retreat_frame) {
        goto_frame(std::max(*frame_idx - step, 0));  // clamp within current file
        return;
    }
    if (can_retreat_file) {
        open_file_keep_camera(input_files[--file_idx]);
        return;
    }
    if (has_frames) set_warning("First frame");
    else if (input_files.size() > 1) set_warning("First file");
    else set_warning("Not a multi-frame file");
}

void AppHost::cmd_jump(const Command& cmd) {
    const bool has_frames = frame_idx && !frames.empty();
    if (!has_frames) { set_warning("Not a multi-frame file"); return; }
    int n = 1;
    parse_int_strict(cmd.args[0], n);  // validated in parser; >= 1
    int last = static_cast<int>(frames.size()) - 1;
    int target = std::clamp(n - 1, 0, last);  // N is 1-based (matches "Frame X/Y")
    if (target == *frame_idx) { frame_status(); return; }
    goto_frame(target);
}

void AppHost::cmd_play(const Command& cmd) {
    if (!cmd.args.empty()) {
        double fps = std::stod(cmd.args[0]);  // numeric per the parser (can still be nan)
        if (!std::isfinite(fps) || fps < 0.2 || fps > 60) {
            set_warning("Usage: :play [fps] (0.2-60)");
            return;
        }
        play_fps = fps;
        if (playing) {
            on_play_changed();  // re-arm the clock at the new rate
            frame_status();
            return;
        }
    }
    if (!in_read_mode()) {
        // Nothing to play -> stay in edit mode rather than silently locking the app
        // into read-only chrome-less state.
        if (!is_multiframe()) { set_warning(kNoFramesWarn); return; }
        enter_read_mode();  // :play from edit mode starts the movie
    }
    toggle_play();
}

void AppHost::cmd_opt(const Command& cmd) {
    auto o = parse_opt_args(cmd.args);
    if (o.error) { set_warning("Usage: :o [all] [gfnff|gfn2|gxtb] [n=N] [c=N] [m=N] [l=loose]"); return; }
    int threads = o.threads > 0 ? o.threads : settings().opt_threads;
    if (o.mult == 0) o.mult = infer_multiplicity(mol, o.charge);
    start_optimization(o.all, o.method, o.charge, o.mult, o.level, threads);
}

}  // namespace xyzedit
