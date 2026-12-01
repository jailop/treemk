#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"

#include "ui/editor/Layout.hpp"

using namespace treemk::ui;

namespace {

// Mock: every code point is exactly `unit` px wide (monospace), fixed line
// height. Ideal for golden wrapping behavior without a display.
class MonoMeasurer : public ITextMeasurer {
public:
    explicit MonoMeasurer(int unit = 10, int height = 20)
        : m_unit(unit), m_height(height) {}

    static std::size_t cps(std::string_view t) {
        std::size_t n = 0;
        for (char c : t) {
            if ((static_cast<unsigned char>(c) & 0xC0) != 0x80) {
                ++n;
            }
        }
        return n;
    }

    int textWidth(std::string_view text, LineStyle) const override {
        return static_cast<int>(cps(text)) * m_unit;
    }
    int prefixWidth(std::string_view text, std::size_t codepoints,
                    LineStyle) const override {
        return static_cast<int>(std::min(codepoints, cps(text))) * m_unit;
    }
    int lineHeight(LineStyle) const override { return m_height; }

private:
    int m_unit;
    int m_height;
};

}  // namespace

TEST_CASE("layout: utf8 codepoint helpers") {
    std::string s = "aé☃z";  // 1+2+3+1 bytes, 4 code points
    CHECK(codepointCount(s) == 4);
    CHECK(byteOffsetOfCodepoint(s, 2) == 3);
    CHECK(codepointIndexOf(s, 3) == 2);
    CHECK(codepointIndexOf(s, 6) == 3);  // z is cp index 3
    CHECK(byteOffsetOfCodepoint(s, 99) == s.size());
}

TEST_CASE("layout: short line = single visual line") {
    MonoMeasurer m(10, 20);
    auto v = wrapLine("hello", 100, LineStyle::Text, m, 100);
    REQUIRE(v.size() == 1);
    CHECK(v[0].start == 100);
    CHECK(v[0].length == 5);
    CHECK(v[0].y == 0);
}

TEST_CASE("layout: word wrap never splits inside a word") {
    MonoMeasurer m(10, 20);
    // 10 code points * 10px = 100; wrap at 60 -> "aa bb" | "cc dd ee"?
    auto v = wrapLine("aa bb cc dd ee", 0, LineStyle::Text, m, 60);
    // widths: "aa bb " = 60 fits ("aa bb" + space)... verify no mid-word split
    for (const VisualLine& l : v) {
        CHECK(l.length <= 6);
    }
    // reconstruct: segments cover the line contiguously
    std::size_t pos = 0;
    for (const VisualLine& l : v) {
        CHECK(l.start == pos);
        pos += l.length;
    }
    CHECK(pos == 14);
}

TEST_CASE("layout: y offsets follow line height") {
    MonoMeasurer m(10, 20);
    auto v = wrapLine("one two three four", 5, LineStyle::Text, m, 50);
    REQUIRE(v.size() >= 2);
    for (std::size_t i = 0; i < v.size(); ++i) {
        CHECK(v[i].y == static_cast<int>(i) * 20);
    }
}

TEST_CASE("layout: overlong word hard-splits at code points") {
    MonoMeasurer m(10, 20);
    auto v = wrapLine("abcdefghij", 0, LineStyle::Text, m, 30);
    REQUIRE(v.size() == 4);  // 3+3+3+1
    CHECK(v[0].length == 3);
    CHECK(v[3].length == 1);
    std::size_t pos = 0;
    for (const VisualLine& l : v) {
        CHECK(l.start == pos);
        pos += l.length;
    }
    CHECK(pos == 10);
}

TEST_CASE("layout: overlong word with utf-8 splits whole code points") {
    MonoMeasurer m(20, 24);
    std::string word = "ab☃☃cd";  // 6 code points, 10 bytes
    auto v = wrapLine(word, 7, LineStyle::Text, m, 60);  // 3 cp per line
    REQUIRE(v.size() == 2);
    CHECK(v[0].length == 5);  // 'a','b','☃' = 1+1+3
    CHECK(v[1].length == 5);
    // Every segment must start on a code-point boundary (no split inside a
    // multi-byte character).
    for (const VisualLine& l : v) {
        std::size_t off = l.start - 7;  // lineStart offset in this test
        if (off > 0) {
            unsigned char first = static_cast<unsigned char>(word[off]);
            CHECK((first & 0xC0) != 0x80);
        }
    }
}

TEST_CASE("layout: heading style keeps its larger line height") {
    class BigHeading : public MonoMeasurer {
    public:
        int lineHeight(LineStyle s) const override {
            return isHeadingStyle(s) ? 48 : 20;
        }
    } m;
    auto v = wrapLine("x x x x x", 0, LineStyle::Heading1, m, 40);
    REQUIRE(v.size() >= 2);
    CHECK(v[1].y == 48);
}
