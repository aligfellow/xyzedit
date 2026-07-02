#include <catch2/catch_test_macros.hpp>

#include <set>
#include <string>

#include "core/commands.h"

using namespace xyzedit;

TEST_CASE("registry - every verb parses to its declared type") {
    // The parser dispatches through the table, so every verb (incl. aliases) must
    // resolve to its spec's type. Bare verbs may carry an arg error; only the type
    // is checked here.
    for (const auto& spec : command_specs()) {
        for (const auto& verb : spec.verbs) {
            INFO("verb: " << verb);
            REQUIRE(parse_command(verb).type == spec.type);
        }
    }
}

TEST_CASE("registry - verbs are unique across commands") {
    std::set<std::string> seen;
    for (const auto& spec : command_specs())
        for (const auto& v : spec.verbs) {
            INFO("verb: " << v);
            REQUIRE(seen.insert(v).second);
        }
}

TEST_CASE("registry - covers every distinct CmdType (none NONE)") {
    std::set<int> types;
    for (const auto& spec : command_specs()) {
        REQUIRE(spec.type != CmdType::NONE);
        types.insert(static_cast<int>(spec.type));
        REQUIRE(!spec.verbs.empty());
        REQUIRE(!spec.usage.empty());
        REQUIRE(!spec.help.empty());
        REQUIRE(!spec.group.empty());
    }
    // One spec per type, and one type per spec.
    REQUIRE(types.size() == command_specs().size());
}

TEST_CASE("registry - generated help mentions every command") {
    const std::string summary = command_summary();
    const std::string block = command_help_block();
    for (const auto& spec : command_specs()) {
        INFO("command: " << spec.verbs[0]);
        REQUIRE(summary.find(":" + spec.verbs[0]) != std::string::npos);
        REQUIRE(block.find(spec.usage) != std::string::npos);
        REQUIRE(block.find(spec.help) != std::string::npos);
    }
}

TEST_CASE("registry - unknown verb rejected") {
    REQUIRE(find_command("d") != nullptr);
    REQUIRE(find_command("zzz") == nullptr);
    REQUIRE_FALSE(parse_command("zzz").error.empty());
}
