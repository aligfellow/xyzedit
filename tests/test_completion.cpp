#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <filesystem>
#include <fstream>

#include "core/completion.h"

using namespace xyzedit;
namespace fs = std::filesystem;

// Temp tree shared by the cases below:
//   alpha.xyz  alphabet.xyz  beta.xyz  notes.txt  .hidden.xyz  traj/{run1,run2}.xyz
//   junk/cache.txt  deep/sub/mol.xyz  __pycache__/{x.pyc,run3.xyz} (dunder dir)
struct CompletionTree {
    fs::path root;
    CompletionTree() {
        root = fs::temp_directory_path() / "xyzedit_completion_test";
        fs::remove_all(root);
        fs::create_directories(root / "traj");
        fs::create_directories(root / "junk");
        fs::create_directories(root / "deep" / "sub");
        fs::create_directories(root / "__pycache__");
        for (const char* f : {"alpha.xyz", "alphabet.xyz", "beta.xyz", "notes.txt",
                              ".hidden.xyz", "traj/run1.xyz", "traj/run2.xyz",
                              "junk/cache.txt", "deep/sub/mol.xyz",
                              "__pycache__/x.pyc", "__pycache__/run3.xyz"})
            std::ofstream(root / f) << "0\n\n";
    }
    ~CompletionTree() { fs::remove_all(root); }
    std::string p(const std::string& rel = "") const {
        return (root / rel).string();
    }
};

TEST_CASE("has_wildcards") {
    REQUIRE(has_wildcards("f*.xyz"));
    REQUIRE(has_wildcards("run?.xyz"));
    REQUIRE_FALSE(has_wildcards("plain.xyz"));
}

TEST_CASE("expand_tilde") {
    const char* home = std::getenv("HOME");
    if (home && *home) {
        REQUIRE(expand_tilde("~/x.xyz") == std::string(home) + "/x.xyz");
        REQUIRE(expand_tilde("~") == std::string(home));
    }
    REQUIRE(expand_tilde("~user/x.xyz") == "~user/x.xyz");  // unsupported form
    REQUIRE(expand_tilde("a/~b") == "a/~b");
}

TEST_CASE("expand_xyz_glob") {
    CompletionTree t;

    SECTION("no wildcards passes through untouched") {
        auto m = expand_xyz_glob("does_not_exist.xyz");
        REQUIRE(m == std::vector<std::string>{"does_not_exist.xyz"});
    }
    SECTION("star matches .xyz files only, sorted") {
        auto m = expand_xyz_glob(t.p("al*"));
        REQUIRE(m == std::vector<std::string>{t.p("alpha.xyz"), t.p("alphabet.xyz")});
        m = expand_xyz_glob(t.p("*"));  // skips notes.txt, the traj dir, dotfiles
        REQUIRE(m == std::vector<std::string>{t.p("alpha.xyz"), t.p("alphabet.xyz"),
                                              t.p("beta.xyz")});
    }
    SECTION("? and wildcarded directories; * skips dunder dirs") {
        auto m = expand_xyz_glob(t.p("*/run?.xyz"));  // no __pycache__/run3.xyz
        REQUIRE(m == std::vector<std::string>{t.p("traj/run1.xyz"), t.p("traj/run2.xyz")});
    }
    SECTION("dot/dunder names only match opted-in patterns") {
        REQUIRE(expand_xyz_glob(t.p(".h*")) == std::vector<std::string>{t.p(".hidden.xyz")});
        REQUIRE(expand_xyz_glob(t.p("__*/run?.xyz")) ==
                std::vector<std::string>{t.p("__pycache__/run3.xyz")});
    }
    SECTION("no match yields empty") {
        REQUIRE(expand_xyz_glob(t.p("zz*")).empty());
    }
}

TEST_CASE("CmdCompleter :e paths") {
    CompletionTree t;
    CmdCompleter c;

    SECTION("unique file completes fully") {
        REQUIRE(c.next("e " + t.p("be")) == "e " + t.p("beta.xyz"));
    }
    SECTION("ambiguous extends to the common prefix, then cycles") {
        std::string line = *c.next("e " + t.p("al"));
        REQUIRE(line == "e " + t.p("alpha"));
        line = *c.next(line);
        REQUIRE(line == "e " + t.p("alpha.xyz"));
        line = *c.next(line);
        REQUIRE(line == "e " + t.p("alphabet.xyz"));
        line = *c.next(line);
        REQUIRE(line == "e " + t.p("alpha.xyz"));  // wraps
    }
    SECTION("directories complete with a slash and Tab steps inside") {
        std::string line = *c.next("e " + t.p("tr"));
        REQUIRE(line == "e " + t.p("traj") + "/");
        line = *c.next(line);
        REQUIRE(line == "e " + t.p("traj/run"));  // common prefix of run1/run2
    }
    SECTION("only the last token is completed") {
        REQUIRE(c.next("e a.xyz " + t.p("be")) == "e a.xyz " + t.p("beta.xyz"));
    }
    SECTION("wildcards expand in place") {
        REQUIRE(c.next("e " + t.p("al*")) ==
                "e " + t.p("alpha.xyz") + " " + t.p("alphabet.xyz"));
        REQUIRE_FALSE(c.next("e " + t.p("zz*")).has_value());
    }
    SECTION("dunder dirs like __pycache__ are hidden from listings") {
        // cycle the full listing once: deep/ junk/ traj/ + 3 .xyz, no __pycache__
        std::string line = *c.next("e " + t.p(""));
        for (int i = 0; i < 6; ++i) {
            REQUIRE(line.find("__pycache__") == std::string::npos);
            line = *c.next(line);
        }
    }
    SECTION("...until a leading '_' opts in") {
        REQUIRE(c.next("e " + t.p("_")) == "e " + t.p("__pycache__") + "/");
    }
    SECTION("editing the line restarts completion") {
        c.next("e " + t.p("al"));
        c.reset();
        REQUIRE(c.next("e " + t.p("be")) == "e " + t.p("beta.xyz"));
    }
    SECTION("no completion without an argument or for other verbs") {
        REQUIRE_FALSE(c.next("e").has_value());
        REQUIRE_FALSE(c.next("d 1 2").has_value());
    }
}

TEST_CASE("CmdCompleter :f fragment names") {
    CompletionTree t;
    CmdCompleter c;
    c.set_fragments_dir(t.p());  // stems: .hidden, alpha, alphabet, beta

    std::string line = *c.next("f al");
    REQUIRE(line == "f alpha");
    REQUIRE(*c.next(line) == "f alpha");     // cycle: full names
    REQUIRE(*c.next("f alpha") == "f alphabet");
    REQUIRE(*c.next("f be") == "f beta");
}
