#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"

#include "treemk/images.hpp"
#include "treemk/tables.hpp"

using namespace treemk::core;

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
