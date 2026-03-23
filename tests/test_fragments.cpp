#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>

#include "core/fragments.h"
#include "core/smiles.h"

using namespace xyzedit;
using Catch::Matchers::WithinAbs;

TEST_CASE("SMILES to molecule - ethanol") {
    auto mol = smiles_to_mol("CCO");
    // CCO = ethanol: 2C + 1O + 6H = 9 atoms (with explicit H)
    REQUIRE(mol.size() == 9);

    int nC = 0, nO = 0, nH = 0;
    for (auto& a : mol.atoms) {
        if (a.Z == 6) nC++;
        else if (a.Z == 8) nO++;
        else if (a.Z == 1) nH++;
    }
    REQUIRE(nC == 2);
    REQUIRE(nO == 1);
    REQUIRE(nH == 6);
}

TEST_CASE("SMILES invalid") {
    REQUIRE_THROWS(smiles_to_mol("not_a_smiles_XYZ!!!"));
}

TEST_CASE("Fragment merge: replace H with CH4 (hot=C)") {
    // MeOH: C-O with Hs -> 1C + 1O + 4H = 6 atoms
    auto meoh = smiles_to_mol("CO");
    REQUIRE(meoh.size() == 6);

    auto ch4 = smiles_to_mol("[CH4]");
    REQUIRE(ch4.size() == 5);

    // Find an H on the carbon in MeOH
    int meoh_C = -1;
    for (int i = 0; i < meoh.size(); ++i)
        if (meoh.atoms[i].Z == 6) { meoh_C = i; break; }
    int target_H = -1;
    for (int nb : meoh.adj[meoh_C])
        if (meoh.atoms[nb].Z == 1) { target_H = nb; break; }
    REQUIRE(target_H >= 0);

    int hot_C = -1;
    for (int i = 0; i < ch4.size(); ++i)
        if (ch4.atoms[i].Z == 6) { hot_C = i; break; }

    // Replace H with CH4's C (hot). C has valence 4.
    // C brings 4H + 1 new bond to parent = 5 bonds. Trim 1H.
    // Result: 6 - 1(H removed) + 5(CH4) - 1(trimmed H) = 9 = ethanol
    auto result = merge_fragment(meoh, ch4, target_H, hot_C);
    REQUIRE(result.ok);
    REQUIRE(meoh.size() == 9);

    // All connected
    std::vector<bool> vis(meoh.size(), false);
    std::vector<int> q = {0};
    vis[0] = true;
    for (int h = 0; h < (int)q.size(); ++h)
        for (int nb : meoh.adj[q[h]])
            if (!vis[nb]) { vis[nb] = true; q.push_back(nb); }
    REQUIRE(std::count(vis.begin(), vis.end(), true) == meoh.size());

    // 2C + 1O + 6H = ethanol
    int nC = 0, nO = 0, nH = 0;
    for (auto& a : meoh.atoms) {
        if (a.Z == 6) nC++;
        else if (a.Z == 8) nO++;
        else if (a.Z == 1) nH++;
    }
    REQUIRE(nC == 2);
    REQUIRE(nO == 1);
    REQUIRE(nH == 6);
}

TEST_CASE("Fragment merge: replace heavy atom clobbers terminal Hs") {
    // Ethane: C-C with Hs -> 2C + 6H = 8 atoms
    auto ethane = smiles_to_mol("CC");
    REQUIRE(ethane.size() == 8);

    // Phenol fragment from SMILES
    auto phenol = smiles_to_mol("c1ccccc1O");
    int phenol_O = -1;
    for (int i = 0; i < phenol.size(); ++i)
        if (phenol.atoms[i].Z == 8) { phenol_O = i; break; }
    REQUIRE(phenol_O >= 0);

    // Find one of the carbons in ethane
    int target_C = -1;
    for (int i = 0; i < ethane.size(); ++i)
        if (ethane.atoms[i].Z == 6) { target_C = i; break; }

    // Count terminal Hs on target_C
    int n_terminal_H = 0;
    for (int nb : ethane.adj[target_C])
        if (ethane.atoms[nb].Z == 1 && ethane.adj[nb].size() == 1)
            n_terminal_H++;
    REQUIRE(n_terminal_H == 3);

    int ethane_before = ethane.size();

    // Replace C (+ its 3 terminal Hs) with phenol's O
    auto result = merge_fragment(ethane, phenol, target_C, phenol_O);
    REQUIRE(result.ok);

    // ethane(8) - 4(C + 3H clobbered) + phenol_size - 1(O valence trim) = result
    // Phenol O: ring bond + H + new bond to parent = 3. Valence 2. Trim 1H.
    REQUIRE(ethane.size() == ethane_before - 4 + phenol.size() - 1);

    // Should have exactly 1 oxygen (the phenol O that replaced C)
    int nO = 0;
    for (auto& a : ethane.atoms)
        if (a.Z == 8) nO++;
    REQUIRE(nO == 1);

    // All connected
    std::vector<bool> vis(ethane.size(), false);
    std::vector<int> q = {0};
    vis[0] = true;
    for (int h = 0; h < (int)q.size(); ++h)
        for (int nb : ethane.adj[q[h]])
            if (!vis[nb]) { vis[nb] = true; q.push_back(nb); }
    REQUIRE(std::count(vis.begin(), vis.end(), true) == ethane.size());
}

TEST_CASE("Fragment merge: water O replaces H, valence trims to OH") {
    // Methane CH4: 1C + 4H = 5 atoms
    auto ch4 = smiles_to_mol("[CH4]");
    REQUIRE(ch4.size() == 5);

    // Water H-O-H: 1O + 2H = 3 atoms
    auto water = smiles_to_mol("O");
    REQUIRE(water.size() == 3);

    int hot_O = -1;
    for (int i = 0; i < water.size(); ++i)
        if (water.atoms[i].Z == 8) { hot_O = i; break; }
    REQUIRE(hot_O >= 0);

    // Find an H on carbon to replace
    int target_H = -1;
    for (int i = 0; i < ch4.size(); ++i)
        if (ch4.atoms[i].Z == 1) { target_H = i; break; }

    // Replace H with O (hot). O brings 2H, but valence=2 and now has
    // 3 bonds (C + 2H). Should trim 1H -> C-O-H = methanol.
    auto result = merge_fragment(ch4, water, target_H, hot_O);
    REQUIRE(result.ok);

    // Count: CH4(5) - 1(H removed) + water(3) - 1(H trimmed) = 6 = methanol
    REQUIRE(ch4.size() == 6);

    int nC = 0, nO = 0, nH = 0;
    for (auto& a : ch4.atoms) {
        if (a.Z == 6) nC++;
        else if (a.Z == 8) nO++;
        else if (a.Z == 1) nH++;
    }
    REQUIRE(nC == 1);
    REQUIRE(nO == 1);
    REQUIRE(nH == 4);  // 3 from CH4 + 1 from water (after trim)
}
