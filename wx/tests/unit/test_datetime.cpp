#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"

#include "treemk/datetime.hpp"
#include "treemk/markdown.hpp"

using treemk::core::dt::toStrftime;
using treemk::core::countDocument;

TEST_CASE("datetime: Qt-style token translation") {
    CHECK(toStrftime("yyyy-MM-dd") == "%Y-%m-%d");
    CHECK(toStrftime("HH:mm") == "%H:%M");
    CHECK(toStrftime("yy/MM/dd HH:mm:ss") == "%y/%m/%d %H:%M:%S");
    CHECK(toStrftime("'quoted' yyyy") == "quoted %Y");
    CHECK(toStrftime("hmm'x'") == "h%Mx");  // lone h stays literal; mm -> minute
    CHECK(toStrftime("12:00") == "12:00");  // no tokens
}

TEST_CASE("markdown: countDocument words/chars/lines") {
    auto a = countDocument("hello world\nagain and again\n");
    CHECK(a.words == 5);
    CHECK(a.lines == 2);
    CHECK(a.chars == 28);
    auto b = countDocument("");
    CHECK(b.words == 0);
    CHECK(b.lines == 0);
    auto c = countDocument("--- *** ...");  // punctuation-only runs
    CHECK(c.words == 0);
    auto d = countDocument("caf\xc3\xa9 latte");  // utf8 one word? two
    CHECK(d.words == 2);
    CHECK(d.chars == 10);  // 10 code points
    auto e = countDocument("one");  // no trailing newline
    CHECK(e.lines == 1);
}
