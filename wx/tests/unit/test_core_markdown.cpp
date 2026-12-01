#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"

#include "treemk/markdown.hpp"
#include "treemk/regex.hpp"

using namespace treemk::core;

TEST_CASE("regex: lookbehind patterns work (std::regex could not)") {
    Regex bold(R"((\*\*|__)(?=\S)(.+?)(?<=\S)\1)");
    REQUIRE(bold.valid());
    Match m = bold.match("some **bold text** here");
    REQUIRE(!m.empty());
    CHECK(m.group(2) == "bold text");
    CHECK(m.start() == 5);
}

TEST_CASE("regex: findAll iterates without infinite loop on zero-length") {
    Regex r("a*");
    auto all = r.findAll("baab");
    CHECK(all.size() >= 3);
}

TEST_CASE("regex: invalid pattern reports error, stays safe") {
    Regex bad("(unclosed");
    CHECK(!bad.valid());
    CHECK(!bad.error().empty());
    CHECK(bad.findAll("anything").empty());
}

TEST_CASE("markdown: wiki link parsing (links.md §1)") {
    auto links = parseWikiLinks("see [[note]] and [[a/b|AB]] plus [[!inc]]");
    REQUIRE(links.size() == 3);
    CHECK(links[0].target == "note");
    CHECK(links[0].display == "note");
    CHECK(!links[0].isInclusion);
    CHECK(links[1].target == "a/b");
    CHECK(links[1].display == "AB");
    CHECK(links[2].isInclusion);
    CHECK(links[2].target == "inc");
}

TEST_CASE("markdown: offsets point at the literal [[...]] span") {
    std::string s = "x [[abc]] y";
    auto links = parseWikiLinks(s);
    REQUIRE(links.size() == 1);
    CHECK(s.substr(links[0].start, links[0].length) == "[[abc]]");
}

TEST_CASE("markdown: image and text links") {
    auto links = parseMarkdownLinks("![alt](img.png) [t](u.md) [x](http://e.c)");
    REQUIRE(links.size() == 3);
    CHECK(links[0].isImage);
    CHECK(links[0].url == "img.png");
    CHECK(links[1].text == "t");
    CHECK(links[2].url == "http://e.c");
    CHECK(isExternalUrl(links[2].url));
    CHECK(!isExternalUrl(links[1].url));
}

TEST_CASE("markdown: task item (tasks.md §1)") {
    CHECK(isTaskItem("- [ ] todo"));
    CHECK(isTaskItem("  * [x] done"));
    CHECK(isTaskItem("+ [.] mixed"));
    CHECK(isTaskItem("- [] empty state"));
    CHECK(!isTaskItem("- plain"));
    TaskItemInfo info = parseTaskItem("  - [x] done thing");
    REQUIRE(info.valid);
    CHECK(info.indent == "  ");
    CHECK(info.marker == "-");
    CHECK(info.state == "x");
    CHECK(info.content == "done thing");
}

TEST_CASE("markdown: state char offset for in-place replacement") {
    std::string line = "- [ ] todo";
    TaskItemInfo info = parseTaskItem(line);
    REQUIRE(info.valid);
    CHECK(line[info.stateStart] == ' ');
    line[info.stateStart] = 'X';
    CHECK(line == "- [X] todo");
}

TEST_CASE("markdown: list item incl. ordered (keys.md §3)") {
    ListItemInfo u = parseListItem("  - item text");
    REQUIRE(u.valid);
    CHECK(!u.ordered);
    CHECK(u.indent == "  ");
    CHECK(u.content == "item text");
    ListItemInfo o = parseListItem("10. tenth");
    REQUIRE(o.valid);
    CHECK(o.ordered);
    CHECK(o.marker == "10.");
    CHECK(o.content == "tenth");
    CHECK(!isListItem("not a list"));
    CHECK(isEmptyBullet("- "));
    CHECK(!isEmptyBullet("- x"));
}

TEST_CASE("markdown: headings, fences, quotes, rules") {
    CHECK(isHeading("## Title"));
    CHECK(!isHeading("####### too deep"));
    CHECK(MarkdownPatterns::codeFence().matches("```python"));
    CHECK(MarkdownPatterns::blockquote().matches("> quoted"));
    CHECK(isHrule("---"));
    CHECK(isHrule("***"));
    CHECK(!isHrule("-- text"));
}

TEST_CASE("markdown: italic does not match inside bold markers") {
    auto spans = MarkdownPatterns::bold().findAll("**bold**");
    CHECK(spans.size() == 1);
    Match i = MarkdownPatterns::italic().match("*it*");
    CHECK(!i.empty());
}

TEST_CASE("indentColumns: spaces 1, tab 4") {
    CHECK(indentColumns("   - x") == 3);
    CHECK(indentColumns("\t- x") == 4);
    CHECK(indentColumns("no indent") == 0);
}

TEST_CASE("markdown: linkAt hit-testing (line-local offsets)") {
    std::string line = "see [[note]] and [t](u.md) plus ![i](p.png) http://x.y";
    auto w = linkAt(line, 8);
    CHECK(w.kind == LinkAtPos::Kind::Wiki);
    CHECK(w.target == "note");
    CHECK(linkAt(line, 2).kind == LinkAtPos::Kind::None);
    auto m = linkAt(line, 21);
    CHECK(m.kind == LinkAtPos::Kind::Markdown);
    CHECK(m.target == "u.md");
    auto img = linkAt(line, 32);
    CHECK(img.kind == LinkAtPos::Kind::Image);
    auto ext = linkAt(line, 44);
    CHECK(ext.kind == LinkAtPos::Kind::External);
    CHECK(ext.target == "http://x.y");
    auto inc = linkAt("[[!inc]]", 3);
    CHECK(inc.kind == LinkAtPos::Kind::Wiki);
    CHECK(inc.target == "!inc");
}

TEST_CASE("markdown: linkSpans for painting") {
    auto spans = linkSpans("[[a]] and [t](x.md) go to http://z.q now");
    REQUIRE(spans.size() == 3);
    CHECK(spans[0].kind == LinkAtPos::Kind::Wiki);
    CHECK(spans[1].kind == LinkAtPos::Kind::Markdown);
    CHECK(spans[2].kind == LinkAtPos::Kind::External);
    // linkAt now agrees with linkSpans
    CHECK(linkAt("[[a]] and [t](x.md)", 2).kind == LinkAtPos::Kind::Wiki);
}

TEST_CASE("markdown: outline extraction skips fenced comments") {
    std::string doc =
        "# Title\n\n```\n# not a heading\n```\n\n"
        "## Section One\n\n### Deep Item\n\n## Section One\n";
    auto out = extractOutline(doc);
    REQUIRE(out.size() == 4);
    CHECK(out[0].level == 1);
    CHECK(out[0].title == "Title");
    CHECK(out[0].slug == "title");
    CHECK(out[1].level == 2);
    CHECK(out[1].line > 0);
    CHECK(out[2].title == "Deep Item");
    // duplicate headings get identical slugs (first-match jump, like ref)
    CHECK(out[3].slug == out[1].slug);
}

TEST_CASE("markdown: styledSpans kinds + marker ranges") {
    auto spans = styledSpans("a **bold** and `code` and [t](u.md) end");
    bool strong=false, code=false, link=false, marker=false;
    for (const auto& sp : spans) {
        if (sp.kind == SpanKind::Strong) strong=true;
        if (sp.kind == SpanKind::Code) code=true;
        if (sp.kind == SpanKind::LinkText) link=true;
        if (sp.kind == SpanKind::Marker) marker=true;
    }
    CHECK(strong);
    CHECK(code);
    CHECK(link);
    CHECK(marker);
    // bold content = "bold" not including ** markers
    for (const auto& sp : spans) {
        if (sp.kind == SpanKind::Strong) {
            CHECK(sp.length == 4);  // "bold"
        }
    }
}

TEST_CASE("markdown: heading prefix is a Marker span") {
    auto spans = styledSpans("### Deep title");
    REQUIRE(!spans.empty());
    CHECK(spans[0].kind == SpanKind::Marker);
    CHECK(spans[0].start == 0);
    CHECK(spans[0].length == 4);  // "### "
}

TEST_CASE("markdown: latexSpans") {
    auto a = latexSpans("energy $E=mc^2$ here");
    REQUIRE(a.size() == 1);
    CHECK(a[0].content == "E=mc^2");
    CHECK(!a[0].display);
    auto b = latexSpans("$$\\int_0^1 x dx$$ alone");
    REQUIRE(b.size() == 1);
    CHECK(b[0].display);
    CHECK(b[0].content == "\\int_0^1 x dx");
    // prices rejected (space-adjacent)
    CHECK(latexSpans("costs $ 5 and 6 $ total").empty());
    auto esc = latexSpans("escaped \\$not$ math");
    CHECK((esc.empty() || esc[0].start == 8));
    // unterminated single $
    CHECK(latexSpans("a $b c").empty());
    // two inline spans
    CHECK(latexSpans("$a$ and $b$").size() == 2);
}

#include "treemk/html.hpp"

TEST_CASE("html: md4c conversion incl. app extensions") {
    std::string h = treemk::core::markdownToHtml(
        "# T\n\n**b** and [l](x.md) and [[w]]\n\n- [x] t\n");
    CHECK(h.find("<h1") != std::string::npos);
    CHECK(h.find("<strong>b</strong>") != std::string::npos);
    CHECK(h.find("<a href=\"x.md\">l</a>") != std::string::npos);
    // task checkbox rendered as input element (md4c tasklist ext)
    const bool taskChecked = h.find("checked") != std::string::npos;
    CHECK(taskChecked);
}
