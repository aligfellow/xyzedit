#include <catch2/catch_test_macros.hpp>

#include "core/commands.h"

using namespace xyzedit;

TEST_CASE("Parse :q") {
    REQUIRE(parse_command("q").type == CmdType::QUIT);
    REQUIRE(parse_command("quit").type == CmdType::QUIT);
    // q! and wq inject a marker arg
    auto force = parse_command("q!");
    REQUIRE(force.type == CmdType::QUIT);
    REQUIRE(force.args.size() == 1);
    REQUIRE(force.args[0] == "!");
    auto wq = parse_command("wq");
    REQUIRE(wq.type == CmdType::QUIT);
    REQUIRE(wq.args.size() == 1);
    REQUIRE(wq.args[0] == "wq");
}

TEST_CASE("Parse edit commands - strict args (registry)") {
    // :swap sym [i]
    REQUIRE(parse_command("swap C").error.empty());
    REQUIRE(parse_command("swap C 1").error.empty());
    REQUIRE_FALSE(parse_command("swap").error.empty());        // needs a symbol
    REQUIRE_FALSE(parse_command("swap C x").error.empty());    // non-int index
    REQUIRE_FALSE(parse_command("swap C 1 2").error.empty());  // too many

    // :atom sym [i]
    REQUIRE(parse_command("atom Mn").error.empty());
    REQUIRE_FALSE(parse_command("atom").error.empty());
    REQUIRE_FALSE(parse_command("atom C 1 2").error.empty());

    // :h / :hh [i]
    REQUIRE(parse_command("h").error.empty());
    REQUIRE(parse_command("h 1").error.empty());
    REQUIRE(parse_command("hot 1").type == CmdType::HOT);
    REQUIRE_FALSE(parse_command("h x").error.empty());
    REQUIRE_FALSE(parse_command("h 1 2").error.empty());
    REQUIRE(parse_command("hh 1").error.empty());
    REQUIRE_FALSE(parse_command("hh x").error.empty());

    // :m [i]
    REQUIRE(parse_command("m").error.empty());
    REQUIRE(parse_command("merge 3").type == CmdType::MERGE);
    REQUIRE_FALSE(parse_command("m x").error.empty());
    REQUIRE_FALSE(parse_command("m 1 2").error.empty());

    // :add [x y z]
    REQUIRE(parse_command("add").error.empty());
    REQUIRE(parse_command("add 1.5 -2 0").type == CmdType::ADD_FRAGMENT);
    REQUIRE_FALSE(parse_command("add 1 2").error.empty());
    REQUIRE_FALSE(parse_command("add 1 2 z").error.empty());
    REQUIRE_FALSE(parse_command("add nan 0 0").error.empty());

    // no-arg-constraint commands
    REQUIRE(parse_command("ah").type == CmdType::ADD_H);
    REQUIRE(parse_command("smi c1ccccc1").type == CmdType::SMILES);
    REQUIRE(parse_command("o all gfn2").type == CmdType::OPT);
    REQUIRE(parse_command("f benzene").type == CmdType::FRAG);
}

TEST_CASE("Parse :w") {
    auto cmd = parse_command("w output.xyz");
    REQUIRE(cmd.type == CmdType::WRITE);
    REQUIRE(cmd.args[0] == "output.xyz");

    REQUIRE(parse_command("w").type == CmdType::WRITE);  // no arg = save current
    REQUIRE_FALSE(parse_command("w a b").error.empty());  // too many
}

TEST_CASE("Parse :e") {
    REQUIRE(parse_command("e mol.xyz").type == CmdType::EDIT);
    REQUIRE_FALSE(parse_command("e").error.empty());  // missing filename
    // Several files / glob patterns are legal (expanded in cmd_edit)
    auto multi = parse_command("e a.xyz b.xyz conf*.xyz");
    REQUIRE(multi.error.empty());
    REQUIRE(multi.args.size() == 3);
}

TEST_CASE("Parse :n / :p - optional step count") {
    // Zero-arg: default step, unchanged behaviour
    auto n = parse_command("n");
    REQUIRE(n.type == CmdType::NEXT);
    REQUIRE(n.error.empty());
    REQUIRE(n.args.empty());

    auto p = parse_command("p");
    REQUIRE(p.type == CmdType::PREV);
    REQUIRE(p.error.empty());

    // One positive-integer arg is captured
    auto n20 = parse_command("n 20");
    REQUIRE(n20.type == CmdType::NEXT);
    REQUIRE(n20.error.empty());
    REQUIRE(n20.args.size() == 1);
    REQUIRE(n20.args[0] == "20");

    REQUIRE(parse_command("next 5").error.empty());
    REQUIRE(parse_command("p 3").error.empty());
    REQUIRE(parse_command("prev 3").error.empty());
    REQUIRE(parse_command("N 3").error.empty());

    // Bad args are rejected
    REQUIRE_FALSE(parse_command("n -3").error.empty());   // non-positive
    REQUIRE_FALSE(parse_command("n 0").error.empty());    // zero
    REQUIRE_FALSE(parse_command("n x").error.empty());    // non-integer
    REQUIRE_FALSE(parse_command("n 2.5").error.empty());  // non-integer
    REQUIRE_FALSE(parse_command("n 1 2").error.empty());  // too many
    REQUIRE_FALSE(parse_command("p -1").error.empty());
    REQUIRE_FALSE(parse_command("p y").error.empty());
}

TEST_CASE("Parse :j - absolute frame jump") {
    // Requires exactly one positive integer
    auto j = parse_command("j 72");
    REQUIRE(j.type == CmdType::JUMP);
    REQUIRE(j.error.empty());
    REQUIRE(j.args.size() == 1);
    REQUIRE(j.args[0] == "72");
    REQUIRE(parse_command("jump 1").error.empty());
    REQUIRE(parse_command("j 1").type == CmdType::JUMP);

    // Bad args are rejected
    REQUIRE_FALSE(parse_command("j").error.empty());      // missing N
    REQUIRE_FALSE(parse_command("j 0").error.empty());    // zero (1-based)
    REQUIRE_FALSE(parse_command("j -1").error.empty());   // negative
    REQUIRE_FALSE(parse_command("j x").error.empty());    // non-integer
    REQUIRE_FALSE(parse_command("j 2.5").error.empty());  // non-integer
    REQUIRE_FALSE(parse_command("j 1 2").error.empty());  // too many
}

TEST_CASE("Parse :d - strict args") {
    // Query: exactly 2 int args
    auto cmd = parse_command("d 3 4");
    REQUIRE(cmd.type == CmdType::DIST);
    REQUIRE(cmd.error.empty());

    // Set: exactly 3 args (2 int + 1 number)
    cmd = parse_command("d 3 4 1.54");
    REQUIRE(cmd.type == CmdType::DIST);
    REQUIRE(cmd.error.empty());

    // Short form works too
    cmd = parse_command("dist 3 4");
    REQUIRE(cmd.type == CmdType::DIST);

    // Errors
    REQUIRE_FALSE(parse_command("d 3").error.empty());           // too few
    REQUIRE_FALSE(parse_command("d 3 4 1.5 extra").error.empty()); // too many
    REQUIRE_FALSE(parse_command("d x 4").error.empty());         // non-integer index
    REQUIRE_FALSE(parse_command("d 3 4 abc").error.empty());     // non-number value
}

TEST_CASE("Parse :bonds - re-detect") {
    REQUIRE(parse_command("bonds").type == CmdType::REDETECT);
    REQUIRE(parse_command("bonds").error.empty());
    REQUIRE(parse_command("redetect").type == CmdType::REDETECT);
    REQUIRE(parse_command("redetect").error.empty());
    REQUIRE_FALSE(parse_command("bonds 1").error.empty());  // takes no args
}

TEST_CASE("Parse :a - strict args") {
    REQUIRE(parse_command("a 1 2 3").error.empty());
    REQUIRE(parse_command("a 1 2 3 120").error.empty());
    REQUIRE(parse_command("ang 1 2 3 120").error.empty());
    REQUIRE_FALSE(parse_command("a 1 2").error.empty());
    REQUIRE_FALSE(parse_command("a 1 2 3 4 5").error.empty());
    REQUIRE_FALSE(parse_command("a 1 2 3 abc").error.empty());
}

TEST_CASE("Parse :t - strict args") {
    REQUIRE(parse_command("t 1 2 3 4").error.empty());
    REQUIRE(parse_command("t 1 2 3 4 60").error.empty());
    REQUIRE(parse_command("tor 1 2 3 4").error.empty());
    REQUIRE_FALSE(parse_command("t 1 2 3").error.empty());
    REQUIRE_FALSE(parse_command("t 1 2 3 4 5 6").error.empty());
    REQUIRE_FALSE(parse_command("t 1 2 3 x").error.empty());
}

TEST_CASE("Parse :b - strict args") {
    REQUIRE(parse_command("b 0 1").error.empty());
    REQUIRE(parse_command("bond 0 1").error.empty());
    REQUIRE(parse_command("bond 0 1").error.empty());
    REQUIRE_FALSE(parse_command("b 0").error.empty());
    REQUIRE_FALSE(parse_command("b 0 1 2").error.empty());
    REQUIRE_FALSE(parse_command("b x 1").error.empty());
}

TEST_CASE("Parse :inv - strict args") {
    // 0, 1, or 3 integer args are accepted
    REQUIRE(parse_command("inv").type == CmdType::INVERT);
    REQUIRE(parse_command("inv").error.empty());
    REQUIRE(parse_command("inv 0").error.empty());
    REQUIRE(parse_command("invert 0").error.empty());
    REQUIRE(parse_command("inv 0 1 2").error.empty());        // center + two groups

    // Errors
    REQUIRE_FALSE(parse_command("inv 0 1").error.empty());     // 2 args rejected
    REQUIRE_FALSE(parse_command("inv 0 1 2 3").error.empty());  // 4 args rejected
    REQUIRE_FALSE(parse_command("inv x").error.empty());       // non-integer
    REQUIRE_FALSE(parse_command("inv 0 1 x").error.empty());   // non-integer group

    REQUIRE(parse_command("i 0").type == CmdType::INVERT);      // short verb
}

TEST_CASE("Parse :mi - no args") {
    REQUIRE(parse_command("mi").type == CmdType::MIRROR);
    REQUIRE(parse_command("mi").error.empty());
    REQUIRE(parse_command("mirror").type == CmdType::MIRROR);
    REQUIRE(parse_command("m").type == CmdType::MERGE);          // :m still merges
    REQUIRE_FALSE(parse_command("mi 0").error.empty());          // takes no target
}

TEST_CASE("Parse :del") {
    REQUIRE(parse_command("del").error.empty());       // delete selection
    REQUIRE(parse_command("del 0 1 2").error.empty()); // delete specific
    REQUIRE_FALSE(parse_command("del x").error.empty());
}

TEST_CASE("Parse :s with ranges and lists") {
    auto cmd = parse_command("s 1-5");
    REQUIRE(cmd.type == CmdType::SELECT);
    REQUIRE(cmd.error.empty());
    REQUIRE(cmd.args == std::vector<std::string>{"1", "2", "3", "4", "5"});

    cmd = parse_command("s 1,2,3");
    REQUIRE(cmd.error.empty());
    REQUIRE(cmd.args == std::vector<std::string>{"1", "2", "3"});

    cmd = parse_command("s 1-3,6 8");
    REQUIRE(cmd.error.empty());
    REQUIRE(cmd.args == std::vector<std::string>{"1", "2", "3", "6", "8"});

    // Deduplicate while preserving first-seen order
    cmd = parse_command("s 1,2,2,3 1-3");
    REQUIRE(cmd.error.empty());
    REQUIRE(cmd.args == std::vector<std::string>{"1", "2", "3"});

    REQUIRE_FALSE(parse_command("s 5-2").error.empty());
    REQUIRE_FALSE(parse_command("s 1-a").error.empty());
    REQUIRE_FALSE(parse_command("s").error.empty());
}

TEST_CASE("Parse unknown") {
    REQUIRE(parse_command("foobar").error.find("Unknown") != std::string::npos);
}

TEST_CASE("Parse empty") {
    REQUIRE(parse_command("").error.find("Empty") != std::string::npos);
}
