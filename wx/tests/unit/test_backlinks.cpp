#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"

#include <chrono>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "treemk/backlinks.hpp"

using treemk::core::backlinks::BacklinkIndex;

TEST_CASE("backlinks: sibling + subdir + case-insensitive resolution") {
    std::map<std::string, std::vector<std::string>> fwd = {
        {"/ws/a.md", {"note", "sub/deep"}},
        {"/ws/Note.MD", {"a"}},                 // case-insensitive target
        {"/ws/sub/deep.md", {"../a", "missing"}},
    };
    BacklinkIndex idx;
    idx.build(fwd);
    CHECK(idx.fileCount() == 3);
    auto b = idx.backlinksOf("/ws/a.md");
    REQUIRE(b.size() == 2);  // a.md <- note link? no: a linked BY Note.MD and deep
    // order sorted by normalized path
    CHECK(b[0] == "/ws/Note.MD");
    CHECK(b[1] == "/ws/sub/deep.md");
    auto bn = idx.backlinksOf("/ws/note.md");  // target of "note" from a.md
    REQUIRE(bn.size() == 1);
    CHECK(bn[0] == "/ws/a.md");
    auto fwdA = idx.forwardsFrom("/ws/sub/deep.md");
    REQUIRE(fwdA.size() == 1);
    CHECK(fwdA[0] == "/ws/a.md");  // "../a" resolved
}

TEST_CASE("backlinks: external/anchor-only ignored, missing dropped") {
    std::map<std::string, std::vector<std::string>> fwd = {
        {"/w/x.md", {"http://e.com", "#sec", "mailto:a@b", "ghost"}},
    };
    BacklinkIndex idx;
    idx.build(fwd);
    CHECK(idx.forwardsFrom("/w/x.md").empty());
    CHECK(idx.backlinksOf("/w/ghost.md").empty());
}

TEST_CASE("backlinks: basename collision -> shortest path wins") {
    std::map<std::string, std::vector<std::string>> fwd = {
        {"/w/start.md", {"dup"}},
        {"/w/dup.md", {}},
        {"/w/deep/inner/dup.md", {}},
    };
    BacklinkIndex idx;
    idx.build(fwd);
    auto b = idx.backlinksOf("/w/dup.md");
    REQUIRE(b.size() == 1);
    CHECK(b[0] == "/w/start.md");
    CHECK(idx.backlinksOf("/w/deep/inner/dup.md").empty());
}

TEST_CASE("backlinks: 10k files build < 100 ms (plan S6 gate)") {
    std::map<std::string, std::vector<std::string>> fwd;

    for (int i = 0; i < 10000; ++i) {
        std::string f = "/ws/dir" + std::to_string(i % 100) + "/note" +
                        std::to_string(i) + ".md";
        // each links to ~3 random-ish others
        std::vector<std::string> t;
        for (int k = 1; k <= 3; ++k) {
            t.push_back("note" +
                        std::to_string((i * 7 + k * 1013) % 10000));
        }
        fwd[f] = std::move(t);
    }
    BacklinkIndex idx;
    auto t0 = std::chrono::steady_clock::now();
    idx.build(fwd);
    auto t1 = std::chrono::steady_clock::now();
    double ms =
        std::chrono::duration<double, std::milli>(t1 - t0).count();
    std::printf("build 10k: %.1f ms\n", ms);
    CHECK(idx.fileCount() == 10000);
    CHECK(ms < 100.0);
    CHECK_FALSE(idx.backlinksOf("/ws/dir0/note0.md").empty());
}
