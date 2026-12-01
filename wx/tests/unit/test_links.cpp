#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"

#include <filesystem>
#include <fstream>

#include "treemk/links.hpp"

using namespace treemk::core::links;
namespace fs = std::filesystem;

namespace {

// Build the workspace fixture from tests/baselines/links/workspace-fixture.md.
struct Workspace {
    fs::path root;
    Workspace() {
        root = fs::temp_directory_path() / "treemk-links-test";
        fs::remove_all(root);
        auto mk = [&](const std::string& rel) {
            fs::path p = root / rel;
            fs::create_directories(p.parent_path());
            std::ofstream(p) << "# " + rel + "\n";
        };
        mk("root.md");
        mk("note.md");
        mk("other.md");
        mk("plain.md");
        mk("Folder With Spaces/deep note.md");
        mk("sub/subnote.md");
        mk("sub/Nested/target.md");
        mk("sub/other.markdown");
        mk("images/pic.png");
    }
    ~Workspace() {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
    std::string rel(const std::string& abs) const {
        return fs::relative(abs, root).string();
    }
    std::string file(const std::string& rel) const {
        return (root / rel).string();
    }
};

ResolveOptions opts(const Workspace& w) {
    ResolveOptions o;
    o.searchDepth = 2;
    o.enforceHomeBoundary = false;  // temp dir is outside home
    o.homeDir = w.root.string();
    return o;
}

}  // namespace

// These cases mirror tests/baselines/links/link-resolution.json exactly; the
// JSON was validated against the reference Qt resolver at tag v0.2-final.
TEST_CASE("links: resolution replays baselines/link-resolution.json") {
    Workspace w;
    auto o = opts(w);
    const std::string cur = w.file("root.md");

    auto expect = [&](std::string_view link, const std::string& want) {
        auto got = resolveRelativeFirst(link, cur, o);
        if (want.empty()) {
            CHECK_FALSE(got.has_value());
        } else {
            REQUIRE(got.has_value());
            CHECK(w.rel(*got) == want);
        }
    };
    expect("sub/subnote.md", "sub/subnote.md");
    expect("sub/subnote", "sub/subnote.md");
    expect("sub/other.markdown", "sub/other.markdown");
    expect("note.md", "note.md");
    expect("note", "note.md");
    expect("images/pic.png", "images/pic.png");
    expect("does-not-exist", "");
}

TEST_CASE("links: wiki bare-name search finds nested/case-insensitive") {
    Workspace w;
    auto o = opts(w);
    const std::string cur = w.file("root.md");

    auto got = resolveWikiTarget("subnote", cur, o);
    REQUIRE(got);
    CHECK(w.rel(*got) == "sub/subnote.md");

    got = resolveWikiTarget("target", cur, o);  // depth 2 nested
    REQUIRE(got);
    CHECK(w.rel(*got) == "sub/Nested/target.md");

    got = resolveWikiTarget("Note", cur, o);  // case-insensitive
    REQUIRE(got);
    CHECK(w.rel(*got) == "note.md");

    got = resolveWikiTarget("deep note", cur, o);  // spaces, depth 1
    REQUIRE(got);
    CHECK(w.rel(*got) == "Folder With Spaces/deep note.md");
}

TEST_CASE("links: up/sibling search from inside sub/") {
    Workspace w;
    auto o = opts(w);
    const std::string cur = w.file("sub/subnote.md");
    auto got = resolveWikiTarget("note", cur, o);  // parent sibling
    REQUIRE(got);
    CHECK(w.rel(*got) == "note.md");
}

TEST_CASE("links: search depth limit") {
    Workspace w;
    auto o = opts(w);
    o.searchDepth = 0;
    // from root.md, "target" lives 2 levels down -> not found at depth 0
    CHECK_FALSE(resolveWikiTarget("target", w.file("root.md"), o).has_value());
    // but a sibling still resolves at depth 0
    CHECK(resolveWikiTarget("note", w.file("root.md"), o).has_value());
}

TEST_CASE("links: parseLinkTarget anchors (links.md §1)") {
    CHECK(parseLinkTarget("#only").internalOnly);
    CHECK(parseLinkTarget("#only").anchor == "only");
    auto t = parseLinkTarget("other.md#Section B");
    CHECK(t.file == "other.md");
    CHECK(t.anchor == "section-b");
    CHECK_FALSE(t.internalOnly);
    CHECK(parseLinkTarget("plain").file == "plain");
    CHECK(parseLinkTarget("plain").anchor.empty());
}

TEST_CASE("links: create-on-missing initial content (links.md §4)") {
    CHECK(initialFileContent("My Note", "/x/y.md") == "# My Note\n\n");
    CHECK(initialFileContent("", "/dir/deep note.md") == "# deep note\n\n");
    CHECK(initialFileContent("", "/dir/noext") == "# noext\n\n");
}

TEST_CASE("links: external url detection") {
    CHECK(isExternal("http://x"));
    CHECK(isExternal("https://x"));
    CHECK(isExternal("mailto:a@b"));
    CHECK(!isExternal("note.md"));
    CHECK(!isExternal("sub/x"));
}
