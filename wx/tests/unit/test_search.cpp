#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"

#include "treemk/search.hpp"

using namespace treemk::core::search;

TEST_CASE("search: literal, case-insensitive default") {
    std::vector<std::pair<std::string, std::string>> docs = {
        {"a.md", "Hello World\nsecond line\nhello again"},
        {"b.md", "nothing here"},
    };
    auto hits = searchDocuments(docs, "hello");
    REQUIRE(hits.size() == 2);
    CHECK(hits[0].path == "a.md");
    CHECK(hits[0].line == 0);
    CHECK(hits[0].column == 0);
    CHECK(hits[1].line == 2);
}

TEST_CASE("search: case sensitive + column") {
    std::vector<std::pair<std::string, std::string>> docs = {
        {"a.md", "xx Hello yy\nzz hello"},
    };
    SearchOptions o;
    o.caseSensitive = true;
    auto hits = searchDocuments(docs, "hello", o);
    REQUIRE(hits.size() == 1);
    CHECK(hits[0].line == 1);
    CHECK(hits[0].column == 3);
}

TEST_CASE("search: regex incl. invalid pattern safe") {
    std::vector<std::pair<std::string, std::string>> docs = {
        {"a.md", "x 42 y\nz 7 w"},
    };
    SearchOptions o;
    o.regex = true;
    auto hits = searchDocuments(docs, R"(\d+)", o);
    CHECK(hits.size() == 2);
    CHECK(hits[1].line == 1);
    CHECK(searchDocuments(docs, "(bad", o).empty());
}

TEST_CASE("search: maxHits cap") {
    std::string big;
    for (int i = 0; i < 50; ++i) {
        big += "match me\n";
    }
    std::vector<std::pair<std::string, std::string>> docs = {{"f.md", big}};
    SearchOptions o;
    o.maxHits = 5;
    CHECK(searchDocuments(docs, "match", o).size() == 5);
}

TEST_CASE("search: empty query yields nothing") {
    std::vector<std::pair<std::string, std::string>> docs = {{"a", "b"}};
    CHECK(searchDocuments(docs, "").empty());
}
