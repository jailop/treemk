#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"

#include <algorithm>

#include "treemk/importqt.hpp"

using treemk::core::importqt::parse;
using treemk::core::importqt::skipKey;

TEST_CASE("importqt: QSettings INI shape") {
    const std::string ini =
        "[General]\n"
        "autoSaveEnabled=false\n"
        "focusMode=false\n"
        "recentFolders=@Invalid()  \n"
        "mainSplitter=@ByteArray(...)  \n"
        "editor%2FfontSize=13\n"
        "editor%2FautoIndent=true\n"
        "\n"
        "[ai]\n"
        "provider=ollama\n"
        "ollama%2Fmodel=llama3.1\thttp://x\n";
    auto kv = parse(ini);
    auto find = [&](const std::string& k) -> std::string {
        for (auto& e : kv) {
            if (e.key == k) {
                return e.value;
            }
        }
        return {};
    };
    CHECK(find("autoSaveEnabled") == "false");
    CHECK(find("editor/fontSize") == "13");
    CHECK(find("editor/autoIndent") == "true");
    CHECK(find("ai/provider") == "ollama");
    CHECK(find("ai/ollama/model") == "llama3.1\thttp://x");
    // typed markers skipped entirely
    CHECK(find("recentFolders").empty());
    CHECK(find("mainSplitter").empty());
}

TEST_CASE("importqt: quoted values + comments") {
    const std::string ini =
        "; comment\n"
        "# not ini-comment-safe but ok to parse as junk line\n"
        "[general]\n"
        "defaultFolder=\"/home/u/notes\"\n";
    auto kv = parse(ini);
    REQUIRE(kv.size() >= 1);
    bool found = false;
    for (auto& e : kv) {
        if (e.key == "general/defaultFolder") {
            found = e.value == "/home/u/notes";
        }
    }
    CHECK(found);
}

TEST_CASE("importqt: skip rules per baselines keys.md") {
    CHECK(skipKey("mainSplitter"));
    CHECK(skipKey("pos"));
    CHECK(skipKey("previewTheme"));
    CHECK_FALSE(skipKey("editor/fontSize"));
    CHECK_FALSE(skipKey("appearance/appTheme"));
}
