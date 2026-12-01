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
