#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"

#include "treemk/fuzzy.hpp"

using namespace treemk::core;

TEST_CASE("fuzzy: basic subsequence + ranking") {
    auto m = fuzzyMatch("abc", "abc");
    CHECK(m.score > 0);
    CHECK(m.positions.size() == 3);

    CHECK(fuzzyMatch("axbxc", "abc").score == 0);  // not a subsequence
    auto spread = fuzzyMatch("ac", "abc");
    auto adj = fuzzyMatch("ac", "acbbb");
    CHECK(adj.score > spread.score);  // tighter/consecutive preferred
}

TEST_CASE("fuzzy: case insensitive") {
    CHECK(fuzzyMatch("MD", "notes.md").score > 0);
    CHECK(fuzzyMatch("md", "NOTES.MD").score > 0);
}

TEST_CASE("fuzzy: word-start bonus beats mid-word match") {
    auto a = fuzzyMatch("dn", "deep note.md");
    auto b = fuzzyMatch("dn", "abcdnote.md");
    CHECK(a.score > b.score);
}

TEST_CASE("fuzzy: empty query matches everything weakly") {
    CHECK(fuzzyMatch("", "anything").score > 0);
}

TEST_CASE("fuzzy: filter sorts and limits") {
    std::vector<std::string> paths = {"sub/deep note.md", "dn.md",
                                      "notes.md", "other.md",
                                      "a/much/longer/deep note file.md"};
    auto hit = fuzzyFilter(paths, "dn", 10);
    CHECK_FALSE(hit.empty());
    // top hit should be the shortest strong match
    CHECK(hit[0] == "dn.md");
    auto limited = fuzzyFilter(paths, "note", 2);
    CHECK(limited.size() <= 2);
    CHECK(fuzzyFilter(paths, "zzz", 10).empty());
}

TEST_CASE("fuzzy: utf-8 code points") {
    auto m = fuzzyMatch("café", "un café.md");
    CHECK(m.score > 0);
    REQUIRE(m.positions.size() == 4);
    // offsets land on code-point starts: "un café.md" é begins at byte 6
    CHECK(m.positions[3] == 6);
}
