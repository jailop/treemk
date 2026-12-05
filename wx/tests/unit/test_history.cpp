#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"

#include "treemk/history.hpp"

using treemk::core::history::NavigationHistory;

TEST_CASE("history: push/back/forward basics") {
    NavigationHistory h;
    CHECK_FALSE(h.canBack());
    h.push("a.md");
    CHECK(h.current() == "a.md");
    h.push("b.md");
    h.push("c.md");
    REQUIRE(h.canBack());
    CHECK(*h.back() == "b.md");
    CHECK(*h.back() == "a.md");
    CHECK_FALSE(h.canBack());
    REQUIRE(h.canForward());
    CHECK(*h.forward() == "b.md");
    CHECK(*h.current() == "b.md");
}

TEST_CASE("history: duplicates ignored") {
    NavigationHistory h;
    h.push("a.md");
    h.push("a.md");
    CHECK(h.size() == 1);
    h.push("b.md");
    h.back();
    h.push("b.md");  // back at a, forward pushed b again — replaces forward
    CHECK(h.size() == 2);
}

TEST_CASE("history: push truncates forward") {
    NavigationHistory h;
    h.push("a");
    h.push("b");
    h.push("c");
    h.back();  // at b
    h.back();  // at a
    h.push("d");
    CHECK_FALSE(h.canForward());
    CHECK(h.size() == 2);
    CHECK(*h.current() == "d");
}

TEST_CASE("history: empty path ignored") {
    NavigationHistory h;
    h.push("");
    CHECK(h.size() == 0);
    CHECK_FALSE(h.current().has_value());
}

TEST_CASE("history: items/cursor snapshot") {
    NavigationHistory h;
    h.push("a");
    h.push("b");
    h.push("c");
    REQUIRE(h.items().size() == 3);
    CHECK(h.cursor() == 2);  // at tail
    CHECK(h.items()[0] == "a");
    CHECK(h.items()[2] == "c");
    h.back();
    CHECK(h.cursor() == 1);  // snapshot unchanged, cursor moved
    CHECK(h.items().size() == 3);
}

TEST_CASE("history: peekAt bounds") {
    NavigationHistory h;
    h.push("a");
    h.push("b");
    CHECK(h.peekAt(0) == "a");
    CHECK(h.peekAt(1) == "b");
    CHECK_FALSE(h.peekAt(2).has_value());
}

TEST_CASE("history: jumpTo moves cursor, keeps list") {
    NavigationHistory h;
    h.push("a");
    h.push("b");
    h.push("c");
    auto got = h.jumpTo(0);
    REQUIRE(got.has_value());
    CHECK(*got == "a");
    CHECK(h.cursor() == 0);
    CHECK(h.canForward());   // forward entries preserved
    CHECK_FALSE(h.canBack());
    CHECK_FALSE(h.jumpTo(9).has_value());  // out of range -> cursor unchanged
    CHECK(h.cursor() == 0);
    // A push after a jump truncates forward entries as usual: [a,b,c] ->
    // jump to b, push z -> [a,b,z] (c replaced).
    h.jumpTo(1);
    h.push("z");
    CHECK(h.items().size() == 3);
    CHECK(h.items()[2] == "z");
    CHECK(*h.current() == "z");
    CHECK_FALSE(h.canForward());
}
