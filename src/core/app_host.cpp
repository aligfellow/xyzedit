#include "core/app_host.h"

#include <algorithm>
#include <cctype>
#include <cstdio>

#include "core/commands.h"
#include "core/elements.h"
#include "core/xyz_io.h"
#include "core/fragments.h"
#include "core/hydrogens.h"
#include "core/math3d.h"
#include "core/paths.h"
#include "core/string_utils.h"
#ifdef HAS_RDKIT
#include "core/smiles.h"
#endif

namespace xyzedit {

// --- Shared utility methods ---

void AppHost::push_undo() { history.push(mol); }

void AppHost::do_undo() {
    if (history.undo(mol)) {
        last_merge_start = -1;
        last_merge_end = -1;
        clear_selection();
        redraw();
        update_title();
        set_status("Undo");
    } else {
        set_warning("Nothing to undo");
    }
}

void AppHost::do_redo() {
    if (history.redo(mol)) {
        last_merge_start = -1;
        last_merge_end = -1;
        clear_selection();
        redraw();
        update_title();
        set_status("Redo");
    } else {
        set_warning("Nothing to redo");
    }
}

bool AppHost::edits_allowed() {
    if (!opt.running) return true;
    set_warning("Optimization running - please wait");
    return false;
}

void AppHost::auto_pick_expendable_h() {
    expendable_h = -1;
    if (hot_atom >= 0 && hot_atom < fragment.size() && fragment.atoms[hot_atom].Z != 1) {
        for (int nb : fragment.adj[hot_atom]) {
            if (fragment.atoms[nb].Z == 1 && fragment.adj[nb].size() == 1) {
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

void AppHost::open_file(const std::string& path) {
    try {
        total_frames = count_xyz_frames(path);
        if (total_frames > 1) {
            frames = read_xyz_trajectory(path);
            frame_idx = 0;
            mol = frames[0];
        } else {
            mol = read_xyz(path);
            frames.clear();
            frame_idx = -1;
            total_frames = 1;
        }
        filepath = path;
        history.clear();
        last_merge_start = -1;
        last_merge_end = -1;
        on_frame_changed();
        update_title();
        char buf[128];
        if (total_frames > 1)
            snprintf(buf, sizeof(buf), "%d atoms, frame 1/%d, %s", mol.size(), total_frames, path.c_str());
        else
            snprintf(buf, sizeof(buf), "%d atoms, %s", mol.size(), path.c_str());
        set_status(buf);
    } catch (const std::exception& e) {
        set_warning(e.what());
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

    if (fragment.atoms[clicked].Z == 1 && fragment.adj[clicked].size() == 1) {
        // Clicked terminal H: set parent as hot, this H as expendable
        hot_atom = fragment.adj[clicked][0];
        expendable_h = clicked;
    } else if (clicked == hot_atom) {
        // Same hot atom: cycle expendable H
        cycle_expendable_h();
    } else {
        // New hot atom
        hot_atom = clicked;
        auto_pick_expendable_h();
    }
}

void AppHost::cycle_expendable_h() {
    if (hot_atom < 0 || hot_atom >= fragment.size()) return;
    std::vector<int> term_h;
    for (int nb : fragment.adj[hot_atom])
        if (fragment.atoms[nb].Z == 1 && fragment.adj[nb].size() == 1)
            term_h.push_back(nb);
    if (term_h.empty()) return;
    int cur = -1;
    for (int i = 0; i < static_cast<int>(term_h.size()); ++i)
        if (term_h[i] == expendable_h) { cur = i; break; }
    expendable_h = term_h[(cur + 1) % term_h.size()];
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

// --- OPT argument parsing ---

static bool is_edit_command(const Command& cmd) {
    return (cmd.type == CmdType::DIST && cmd.args.size() >= 3) ||
           (cmd.type == CmdType::ANGLE && cmd.args.size() >= 4) ||
           (cmd.type == CmdType::TORSION && cmd.args.size() >= 5) ||
           cmd.type == CmdType::DELETE || cmd.type == CmdType::BOND ||
           cmd.type == CmdType::ADD_ATOM || cmd.type == CmdType::ADD_H ||
           cmd.type == CmdType::DEL_H || cmd.type == CmdType::CHANGE ||
           cmd.type == CmdType::INVERT;
}

struct OptArgs {
    bool all = false;
    XtbMethod method = XtbMethod::GFNFF;
    int charge = 0, mult = 1;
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
        else if (tok == "gfnff") r.method = XtbMethod::GFNFF;
        else if (tok.substr(0, 2) == "c=" || tok.substr(0, 5) == "chrg=") {
            try { r.charge = std::stoi(tok.substr(tok.find('=') + 1)); }
            catch (...) { r.error = true; return r; }
        } else if (tok.substr(0, 2) == "m=" || tok.substr(0, 5) == "mult=") {
            try { r.mult = std::stoi(tok.substr(tok.find('=') + 1)); }
            catch (...) { r.error = true; return r; }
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

void AppHost::execute_command(const std::string& cmd_str) {
    try {

    // Strip leading ':' if present (command bar strips it, buttons may not)
    std::string input = cmd_str;
    input.erase(0, input.find_first_not_of(" \t"));
    if (!input.empty() && input[0] == ':') input = input.substr(1);

    // :err — show last optimization error
    std::string trimmed = input;
    while (!trimmed.empty() && (trimmed.back() == ' ' || trimmed.back() == '\t'))
        trimmed.pop_back();
    if (trimmed == "err" || trimmed == "error") {
        if (opt.last_error_detail.empty()) set_warning("No detailed error available");
        else set_status("Error: " + opt.last_error_detail.substr(0, 120));
        return;
    }

    auto cmd = parse_command(input);
    if (!cmd.error.empty()) { set_warning(cmd.error); return; }

    if (opt.running && cmd.type != CmdType::HELP && cmd.type != CmdType::QUIT) {
        set_warning("Optimization running - please wait");
        return;
    }

    if (is_edit_command(cmd)) push_undo();

    switch (cmd.type) {
        case CmdType::QUIT: {
            bool force = (!cmd.args.empty() && cmd.args[0] == "!");
            bool save_quit = (!cmd.args.empty() && cmd.args[0] == "wq");
            if (save_quit && !filepath.empty()) save_file(filepath);
            if (!force && !save_quit && mol.modified) {
                set_warning("Unsaved changes. Use :q! or :wq");
                break;
            }
            quit();
            break;
        }

        case CmdType::WRITE:
            if (!cmd.args.empty()) save_file(cmd.args[0]);
            else if (!filepath.empty()) save_file(filepath);
            else set_warning("No filename. Use :w <filename>");
            break;

        case CmdType::EDIT:
            open_file(cmd.args[0]);
            break;

        case CmdType::DIST: {
            int i = std::stoi(cmd.args[0]), j = std::stoi(cmd.args[1]);
            if (cmd.args.size() == 3) {
                auto r = mol.set_distance(i, j, std::stod(cmd.args[2]));
                if (!r.ok) { set_warning(r.msg); }
                else { update_title(); }
            }
            set_selection({i, j});
            set_status(format_geometry({i, j}));
            redraw();
            break;
        }

        case CmdType::ANGLE: {
            int i = std::stoi(cmd.args[0]), j = std::stoi(cmd.args[1]),
                k = std::stoi(cmd.args[2]);
            if (cmd.args.size() == 4) {
                auto r = mol.set_angle(i, j, k, std::stod(cmd.args[3]));
                if (!r.ok) { set_warning(r.msg); }
                else { update_title(); }
            }
            set_selection({i, j, k});
            set_status(format_geometry({i, j, k}));
            redraw();
            break;
        }

        case CmdType::TORSION: {
            int i = std::stoi(cmd.args[0]), j = std::stoi(cmd.args[1]),
                k = std::stoi(cmd.args[2]), l = std::stoi(cmd.args[3]);
            if (cmd.args.size() == 5) {
                auto r = mol.set_torsion(i, j, k, l, std::stod(cmd.args[4]));
                if (!r.ok) { set_warning(r.msg); }
                else { update_title(); }
            }
            set_selection({i, j, k, l});
            set_status(format_geometry({i, j, k, l}));
            redraw();
            break;
        }

        case CmdType::DELETE: {
            std::vector<int> to_delete;
            if (!cmd.args.empty() && cmd.args[0] == "*") {
                for (int i = 0; i < mol.size(); ++i) to_delete.push_back(i);
            } else if (!cmd.args.empty()) {
                for (auto& a : cmd.args) to_delete.push_back(std::stoi(a));
            } else {
                to_delete = get_selection();
            }
            if (to_delete.empty()) { set_warning("No atoms selected"); break; }
            std::sort(to_delete.rbegin(), to_delete.rend());
            for (int idx : to_delete) mol.remove_atom(idx);
            clear_selection();
            redraw();
            update_title();
            char buf[64];
            snprintf(buf, sizeof(buf), "Deleted %zu atom(s)", to_delete.size());
            set_status(buf);
            break;
        }

        case CmdType::BOND: {
            int i, j;
            if (cmd.args.size() == 2) {
                i = std::stoi(cmd.args[0]); j = std::stoi(cmd.args[1]);
            } else {
                auto sel = get_selection();
                if (sel.size() != 2) { set_warning("Select exactly 2 atoms, or :b i j"); break; }
                i = sel[0]; j = sel[1];
            }
            if (mol.has_bond(i, j)) { mol.remove_bond(i, j); set_status("Bond removed"); }
            else { mol.add_bond(i, j); set_status("Bond added"); }
            redraw();
            update_title();
            break;
        }

        case CmdType::ADD_ATOM: {
            std::string sym = cmd.args[0];
            int Z = element_number(sym);
            if (Z == 0) { set_warning("Unknown element: " + sym); break; }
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

                if (cmd.args.size() >= 2) {
                    int bond_to = std::stoi(cmd.args[1]);
                    if (bond_to < 0 || bond_to >= mol.size()) { set_warning("Invalid atom index"); break; }
                    push_undo();
                    auto r = merge_fragment(mol, fragment, bond_to, hot_atom, expendable_h);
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
            break;
        }

        case CmdType::ADD_H: {
            auto targets = get_selection();
            std::vector<int> args_targets;
            for (auto& x : cmd.args) if (is_int(x)) args_targets.push_back(std::stoi(x));
            if (!args_targets.empty()) targets = args_targets;
            if (targets.empty()) { set_warning("Select atom(s) or give indices"); break; }
            int added = add_hydrogens_geom(mol, targets);
            redraw(); update_title();
            char buf[32]; snprintf(buf, sizeof(buf), ":ah - added %d H", added);
            set_status(buf);
            break;
        }

        case CmdType::DEL_H: {
            auto targets = get_selection();
            std::vector<int> args_targets;
            for (auto& x : cmd.args) if (is_int(x)) args_targets.push_back(std::stoi(x));
            if (!args_targets.empty()) targets = args_targets;
            if (targets.empty()) { set_warning("Select atom(s) or give indices"); break; }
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
            break;
        }

        case CmdType::CHANGE: {
            std::string sym = cmd.args[0];
            int Z = element_number(sym);
            if (Z == 0) { set_warning("Unknown element: " + sym); break; }
            std::vector<int> targets;
            if (cmd.args.size() >= 2) targets.push_back(std::stoi(cmd.args[1]));
            else targets = get_selection();
            if (targets.empty()) { set_warning("Select atom(s) or give index"); break; }
            for (int idx : targets) {
                if (idx >= 0 && idx < mol.size()) {
                    mol.atoms[idx].Z = Z;
                    mol.atoms[idx].symbol = element_symbol(Z);
                }
            }
            mol.modified = true;
            redraw(); update_title();
            set_status(":swap " + sym);
            break;
        }

        case CmdType::HOT: {
            if (fragment.empty()) { set_warning("No fragment loaded"); break; }
            if (cmd.args.empty()) {
                if (hot_atom < 0 || hot_atom >= fragment.size()) { set_warning("No hot atom set"); break; }
                cycle_expendable_h();
            } else {
                int idx = std::stoi(cmd.args[0]);
                if (idx < 0 || idx >= fragment.size()) { set_warning("Invalid fragment atom index"); break; }
                hot_atom = idx;
                auto_pick_expendable_h();
            }
            merge_pending = true;
            clear_selection();
            on_fragment_changed();
            char buf[80];
            if (expendable_h >= 0)
                snprintf(buf, sizeof(buf), "Hot: %s%d, removes H%d - :h to cycle, :m to merge",
                         fragment.atoms[hot_atom].symbol.c_str(), hot_atom, expendable_h);
            else
                snprintf(buf, sizeof(buf), "Hot: %s%d - :m to merge",
                         fragment.atoms[hot_atom].symbol.c_str(), hot_atom);
            set_status(buf);
            break;
        }

        case CmdType::MERGE: {
            if (fragment.empty()) { set_warning("No fragment loaded. Use :smi or :atom first"); break; }
            if (cmd.args.empty() && !mol.empty()) { set_warning("Usage: :m i"); break; }
            if (mol.empty()) {
                push_undo();
                mol = fragment;
                fragment = Molecule{};
                merge_pending = false;
                on_frame_changed();
                redraw(); update_title();
                set_status("Placed fragment");
                break;
            }
            int target = -1;
            if (!cmd.args.empty()) target = std::stoi(cmd.args[0]);
            else { auto sel = get_selection(); if (!sel.empty()) target = sel[0]; }
            if (target < 0 || target >= mol.size()) { set_warning("Invalid target atom index"); break; }
            push_undo();
            auto r = merge_fragment(mol, fragment, target, hot_atom, expendable_h);
            if (!r.ok) { set_warning(r.msg); break; }
            merge_pending = false;
            last_merge_start = r.new_bond_start;
            last_merge_end = r.new_bond_end;
            std::vector<int> new_sel;
            for (int i = r.new_bond_start; i <= r.new_bond_end; ++i) new_sel.push_back(i);
            set_selection(new_sel);
            redraw(); update_title();
            char buf[64];
            snprintf(buf, sizeof(buf), "Merged: %d new atoms", r.new_bond_end - r.new_bond_start + 1);
            set_status(buf);
            break;
        }

        case CmdType::SMILES: {
#ifndef HAS_RDKIT
            set_warning("No RDKit - :smi unavailable. Use XYZ fragments.");
            break;
#else
            std::string smi;
            for (auto& a : cmd.args) smi += a;
            try {
                fragment = smiles_to_mol(smi);
                hot_atom = 0;
                for (int i = 0; i < fragment.size(); ++i)
                    if (fragment.atoms[i].Z != 1) { hot_atom = i; break; }
                auto_pick_expendable_h();
                on_fragment_loaded();
                merge_pending = true;
                clear_selection();
                char buf[64];
                snprintf(buf, sizeof(buf), "%d atoms - click target to merge", fragment.size());
                set_status(buf);
            } catch (const std::exception& e) { set_warning(e.what()); }
            break;
#endif
        }

        case CmdType::FRAG: {
            if (cmd.args.empty() || cmd.args[0] == "help") {
                fragment = Molecule{};
                merge_pending = false;
                hot_atom = -1; expendable_h = -1;
                show_frag_list = true;
                on_fragment_loaded();
                set_status(":f name to load");
            } else if (cmd.args[0] == "clear") {
                fragment = Molecule{};
                merge_pending = false;
                hot_atom = -1; expendable_h = -1;
                show_frag_list = false;
                on_fragment_loaded();
                set_status("Fragment cleared");
            } else {
                std::string name = cmd.args[0];
                std::string path = resolve_data_dir("data/fragments") + "/" + name + ".xyz";
                try {
                    fragment = load_fragment(path);
                    hot_atom = 0;
                    for (int i = 0; i < fragment.size(); ++i)
                        if (fragment.atoms[i].Z != 1) { hot_atom = i; break; }
                    expendable_h = -1;
                    for (int nb : fragment.adj[hot_atom])
                        if (fragment.atoms[nb].Z == 1 && fragment.adj[nb].size() == 1)
                            { expendable_h = nb; break; }
                    merge_pending = true;
                    show_frag_list = false;
                    clear_selection();
                    on_fragment_loaded();
                    char buf[64];
                    snprintf(buf, 64, "%s - click target to merge", name.c_str());
                    set_status(buf);
                } catch (const std::exception&) {
                    set_warning("Fragment not found: " + name);
                }
            }
            break;
        }

        case CmdType::INVERT: {
            int center = -1;
            if (!cmd.args.empty()) center = std::stoi(cmd.args[0]);
            else { auto sel = get_selection(); if (!sel.empty()) center = sel[0]; }
            if (center < 0 || center >= mol.size()) { set_warning("Select or specify a stereocenter"); break; }
            auto& nbrs = mol.adj[center];
            if (nbrs.size() < 3) { set_warning("Not a stereocenter (< 3 bonds)"); break; }
            struct Sub { int idx; int sz; };
            std::vector<Sub> cands;
            for (int n : nbrs)
                if (!mol.in_same_ring(center, n))
                    cands.push_back({n, static_cast<int>(mol.downstream(center, n).size())});
            std::sort(cands.begin(), cands.end(), [](const Sub& a, const Sub& b) { return a.sz < b.sz; });
            if (cands.size() < 2) { set_warning("Cannot invert - need 2 non-ring substituents"); break; }
            int na = cands[0].idx, nb_idx = cands[1].idx;
            auto tree_a = mol.downstream(center, na), tree_b = mol.downstream(center, nb_idx);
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
            snprintf(ibuf, sizeof(ibuf), ":inv %d - swapped at %s%d and %s%d",
                     center, mol.atoms[na].symbol.c_str(), na,
                     mol.atoms[nb_idx].symbol.c_str(), nb_idx);
            set_status(ibuf);
            break;
        }

        case CmdType::SELECT: {
            if (!cmd.args.empty() && cmd.args[0] == "*") {
                std::vector<int> all;
                for (int i = 0; i < mol.size(); ++i) all.push_back(i);
                set_selection(all);
            } else if (!cmd.args.empty() && cmd.args[0] == "none") {
                set_selection({});
            } else {
                auto sel = get_selection();
                for (auto& a : cmd.args) {
                    int idx = std::stoi(a);
                    if (idx < 0 || idx >= mol.size()) continue;
                    auto it = std::find(sel.begin(), sel.end(), idx);
                    if (it != sel.end()) sel.erase(it);
                    else sel.push_back(idx);
                }
                set_selection(sel);
            }
            redraw();
            {
                auto sel = get_selection();
                if (sel.empty()) set_status("Selection cleared");
                else set_status(format_geometry(sel));
            }
            break;
        }

        case CmdType::NEXT: {
            if (frame_idx < 0 || frames.empty()) { set_warning("Not a multi-frame file"); break; }
            if (frame_idx >= static_cast<int>(frames.size()) - 1) { set_warning("Last frame"); break; }
            frame_idx++;
            mol = frames[frame_idx];
            history.clear();
            last_merge_start = -1; last_merge_end = -1;
            on_frame_changed();
            update_title();
            char buf[64]; snprintf(buf, sizeof(buf), "Frame %d/%d", frame_idx + 1, total_frames);
            set_status(buf);
            break;
        }

        case CmdType::PREV: {
            if (frame_idx < 0 || frames.empty()) { set_warning("Not a multi-frame file"); break; }
            if (frame_idx <= 0) { set_warning("First frame"); break; }
            frame_idx--;
            mol = frames[frame_idx];
            history.clear();
            last_merge_start = -1; last_merge_end = -1;
            on_frame_changed();
            update_title();
            char buf[64]; snprintf(buf, sizeof(buf), "Frame %d/%d", frame_idx + 1, total_frames);
            set_status(buf);
            break;
        }

        case CmdType::OPT: {
            auto o = parse_opt_args(cmd.args);
            if (o.error) { set_warning("Usage: :o [all] [gfn2] [c=N] [m=N] [l=loose]"); break; }
            start_optimization(o.all, o.method, o.charge, o.mult, o.level);
            break;
        }

        case CmdType::HELP:
            set_status(":d :a :t :b :s :swap :ah :dh :del :atom :smi :f :h :m :inv :o :err :w :e :n :p :q");
            break;

        default:
            set_warning("Not implemented");
            break;
    }

    } catch (const std::exception& e) { set_warning(e.what()); }
}

}  // namespace xyzedit
