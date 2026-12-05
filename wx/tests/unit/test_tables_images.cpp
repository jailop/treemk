#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"

#include <filesystem>
#include <fstream>
#include "treemk/images.hpp"
#include "treemk/tables.hpp"

using namespace treemk::core;
namespace fs = std::filesystem;

TEST_CASE("images: full-line image block") {
    auto b = parseImageBlock("![Screenshot of app](assets/pic.png)");
    REQUIRE(b.valid);
    CHECK(b.alt == "Screenshot of app");
    CHECK(b.pathRaw == "assets/pic.png");
    CHECK(parseImageBlock("  ![x](y.png)  ").valid);
    CHECK(parseImageBlock("text ![x](y.png)").valid == false);
    CHECK(parseImageBlock("![x](y.png) tail").valid == false);
    CHECK(parseImageBlock("[not image](y.png)").valid == false);
    CHECK(parseImageBlock("![x](a.png) ![y](b.png)").valid == false);
}

TEST_CASE("images: resolve is literal-relative only") {
    // Uses real FS: /etc/hostname exists; sibling search must NOT happen.
    auto r = resolveImagePath("../../../etc/hostname",
                              "/home/user/notes/note.md");
    CHECK(r.has_value());
    if (r) {
        CHECK(*r == "/etc/hostname");
    }
    CHECK_FALSE(resolveImagePath("nope-xyz.png", "/tmp/a.md").has_value());
    CHECK_FALSE(resolveImagePath("https://x/y.png", "/tmp/a.md").has_value());
    CHECK(resolveImagePath("/etc/hostname", "/whatever/x.md").has_value());
}

TEST_CASE("images: resolve strips GFM title, keeps spaced paths") {
    // Title form must resolve to the bare path.
    auto r = resolveImagePath("../../../etc/hostname \"My Title\"",
                              "/home/user/notes/note.md");
    REQUIRE(r.has_value());
    CHECK(*r == "/etc/hostname");
    auto r2 = resolveImagePath("../../../etc/hostname 'x'",
                               "/home/user/notes/note.md");
    REQUIRE(r2.has_value());
    CHECK(*r2 == "/etc/hostname");
    // A path that merely contains a space (no quoted title) is preserved:
    // a real file named "with space.png" must resolve via literal relative.
    std::error_code ec;
    fs::path dir = fs::temp_directory_path(ec) / "treemk_img_title_test";
    fs::create_directories(dir / "a b", ec);
    fs::path f = dir / "a b" / "with space.png";
    std::ofstream(f) << "x";
    auto sp = resolveImagePath("a b/with space.png", (dir / "note.md").string());
    REQUIRE(sp.has_value());
    CHECK(*sp == f.string());
    // Titled version of the same spaced path also resolves.
    auto tp = resolveImagePath("a b/with space.png \"T\"",
                               (dir / "note.md").string());
    REQUIRE(tp.has_value());
    CHECK(*tp == f.string());
    fs::remove_all(dir, ec);
}

TEST_CASE("images: nextImageName increments") {
    CHECK(nextImageName({}) == "image_1.png");
    CHECK(nextImageName({"image_1.png", "image_2.png"}) == "image_3.png");
    CHECK(nextImageName({"image_9.png", "note.md", "IMAGE_3.PNG"}) ==
          "image_10.png");
    CHECK(nextImageName({"subdir/image_42.png"}) == "image_43.png");
    CHECK(nextImageName({"image_x.png"}) == "image_1.png");
}

TEST_CASE("tables: delimiter detection + alignments") {
    CHECK(isTableDelimiterLine("|---|:-:|--:|"));
    CHECK(isTableDelimiterLine(" --- | --- "));
    CHECK_FALSE(isTableDelimiterLine("| a | b |"));
    CHECK_FALSE(isTableDelimiterLine("--- not pipes ---"));
    CHECK_FALSE(isTableDelimiterLine("| :: |"));  // no dashes
    auto al = tableAlignments("|:---|:---:|---:|---|");
    REQUIRE(al.size() == 4);
    CHECK(al[0] == Align::Left);
    CHECK(al[1] == Align::Center);
    CHECK(al[2] == Align::Right);
    CHECK(al[3] == Align::Left);
}

TEST_CASE("tables: cell spans are line-local and exact") {
    std::string row = "| alpha |  bb  |c|";
    auto cells = tableCells(row);
    REQUIRE(cells.size() == 3);
    CHECK(cells[0].text == "alpha");
    CHECK(row.substr(cells[0].start, cells[0].length).find("alpha") !=
          std::string::npos);
    CHECK(cells[1].text == "bb");
    CHECK(cells[2].text == "c");
    // escaped pipe stays in one cell
    auto esc = tableCells("a\\|b|c");
    REQUIRE(esc.size() == 2);
    // text resolves \| -> |; the byte span keeps the raw backslash so
    // painting stays position-exact over the original line.
    CHECK(esc[0].text == "a|b");
    CHECK(esc[0].length == 4);
}

TEST_CASE("tables: block parse incl. ragged rows") {
    std::string doc =
        "# t\n\n"
        "| Col A | Col B |\n"
        "|:------|------:|\n"
        "| 1     | 2     |\n"
        "| 3     | 4     | 5\n"
        "\n"
        "No table here.\n";
    // header line index: doc lines: 0 "# t",1 "",2 header,3 delim,4 row,5 row
    TableBlock tb;
    REQUIRE(parseTableBlock(doc, 2, tb));
    CHECK(tb.startLine == 2);
    CHECK(tb.endLine == 5);
    CHECK(tb.columns == 2);
    REQUIRE(tb.aligns.size() == 2);
    CHECK(tb.aligns[0] == Align::Left);
    CHECK(tb.aligns[1] == Align::Right);
    REQUIRE(tb.rows.size() == 4);  // header+delim+2 data
    CHECK(tb.rows[0].header);
    CHECK(tb.rows[1].delimiter);
    CHECK(tb.rows[3].cells.size() == 3);  // ragged row keeps its 3rd cell
    TableBlock nope;
    CHECK_FALSE(parseTableBlock(doc, 0, nope));
    CHECK_FALSE(parseTableBlock(doc, 7, nope));
}

namespace {
// 1 byte == 1 px fake measurer (ASCII test strings).
int adv1x(const void*, const char* d, std::size_t n) {
    (void)d;
    return static_cast<int>(n);
}
treemk::core::CellMeasurer meas1x() { return {nullptr, &adv1x}; }
}  // namespace

TEST_CASE("tables: resolveTableCell builds cp->byte map with escape") {
    // "a\|bc": resolved "abc" (3 cps); span bytes: a(0) \(1) |(2) b(3) c(4)
    // Span "a\|bc": escape resolves to a literal '|' -> text "a|bc".
    // Bytes: a(0) \(1) |(2) b(3) c(4).
    auto r = treemk::core::resolveTableCell("a\\|bc");
    CHECK(r.text == "a|bc");
    REQUIRE(r.cpByte.size() == 5);  // 4 cps + sentinel
    CHECK(r.cpByte[0] == 0);
    CHECK(r.cpByte[1] == 1);
    CHECK(r.cpByte[2] == 3);  // 'b' after the 2-byte escape
    CHECK(r.cpByte[3] == 4);
    CHECK(r.cpByte[4] == 5);  // sentinel == span size
}

TEST_CASE("tables: wrapResolvedCell word wrap") {
    auto r = treemk::core::resolveTableCell("hello big world");
    auto f = treemk::core::wrapResolvedCell(r, meas1x(), 5);
    REQUIRE(f.size() == 3);
    CHECK(f[0].text == "hello");
    CHECK(f[0].cpStart == 0);
    CHECK(f[0].cpCount == 5);
    CHECK(f[1].text == "big");
    CHECK(f[1].cpStart == 6);  // space at cp5 consumed as break
    CHECK(f[2].text == "world");
    CHECK(f[2].cpStart == 10);
}

TEST_CASE("tables: wrapResolvedCell hard-splits overlong word") {
    auto r = treemk::core::resolveTableCell("abcdefgh");
    auto f = treemk::core::wrapResolvedCell(r, meas1x(), 3);
    REQUIRE(f.size() == 3);
    CHECK(f[0].text == "abc");
    CHECK(f[1].text == "def");
    CHECK(f[2].text == "gh");
    CHECK(f[2].cpStart == 6);
}

TEST_CASE("tables: wrapResolvedCell fits whole text in one fragment") {
    auto r = treemk::core::resolveTableCell("short");
    auto f = treemk::core::wrapResolvedCell(r, meas1x(), 100);
    REQUIRE(f.size() == 1);
    CHECK(f[0].text == "short");
    // Trailing space is consumed, not kept.
    auto r2 = treemk::core::resolveTableCell("two words ");
    auto f2 = treemk::core::wrapResolvedCell(r2, meas1x(), 100);
    REQUIRE(f2.size() == 1);
    CHECK(f2[0].text == "two words");
}

TEST_CASE("tables: wrap with escape keeps byte map aligned") {
    // resolved "a|b ccc"; escape means cp1 ('|') sits at byte 3.
    auto r = treemk::core::resolveTableCell("a\\|b ccc");
    CHECK(r.text == "a|b ccc");
    auto f = treemk::core::wrapResolvedCell(r, meas1x(), 4);
    REQUIRE(f.size() == 2);
    CHECK(f[0].text == "a|b");
    CHECK(r.cpByte[f[1].cpStart] == 5);  // 'c' byte offset in span
}
