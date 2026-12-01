#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>

#include "treemk/export.hpp"

// S7.2: diff-test the pandoc pipeline against tests/baselines/export (captured
// from v0.2-final at pandoc 3.6). HTML compared textually after normalizing
// generator-version + date noise (docs/specs/export.md §4); DOCX/PDF only
// container checks (embedded timestamps make bytes unstable). Skips when
// pandoc is missing or its version drifted from the pin.
#ifndef BASELINE_DIR
#define BASELINE_DIR "."
#endif

namespace fs = std::filesystem;
using namespace treemk::core::exportpipeline;

namespace {

std::string readFile(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)),
                       std::istreambuf_iterator<char>());
}

std::string normalizeHtml(const std::string& in) {
    std::string s = in;
    // generator meta line (pandoc version)
    s = std::regex_replace(
        s, std::regex("<meta name=\"generator\" content=\"pandoc[^\"]*\"[^>]*>"),
        "<meta-generator/>");
    // date meta
    s = std::regex_replace(
        s, std::regex("<meta name=\"date\" content=\"[^\"]*\">[^<]*"), "");
    return s;
}

bool pandocMatchesBaseline() {
    FILE* f = popen("pandoc --version 2>/dev/null | head -1", "r");
    if (!f) {
        return false;
    }
    char buf[128] = {0};
    if (!fgets(buf, sizeof buf, f)) {
        pclose(f);
        return false;
    }
    pclose(f);
    const std::string pin = readFile(fs::path(BASELINE_DIR) /
                                     "pandoc-version.txt");
    return std::string(buf).find(pin.substr(0, pin.find('\n'))) !=
           std::string::npos;
}

}  // namespace

TEST_CASE("export: html output matches golden baseline") {
    if (!pandocMatchesBaseline()) {
        WARN("SKIP: pandoc missing or version != baseline pin");
        return;
    }
    fs::path base = BASELINE_DIR;
    fs::path fixtures = base / "fixtures";
    REQUIRE(fs::exists(fixtures));

    for (const fs::directory_entry& e : fs::directory_iterator(fixtures)) {
        if (e.path().extension() != ".md") {
            continue;
        }
        CAPTURE(e.path().string());
        const std::string name = e.path().stem().string();
        fs::path outHtml =
            fs::temp_directory_path() / ("treemk-exp-" + name + ".html");
        fs::remove(outHtml);
        auto args = htmlArgs(e.path().string(), outHtml.string(),
                             false);  // no mermaid-filter on this box
        std::string cmd = "cd " +
                          fs::path(e.path()).parent_path().string() + " && ";
        for (std::size_t i = 0; i < args.argv.size(); ++i) {
            cmd += (i ? " " : "") + ("'" + args.argv[i] + "'");
        }
        cmd += " 2>/dev/null";
        REQUIRE(std::system(cmd.c_str()) == 0);
        REQUIRE(fs::exists(outHtml));

        const std::string got = normalizeHtml(readFile(outHtml));
        const std::string want =
            normalizeHtml(readFile(base / "html" / (name + ".html")));
        CHECK(got == want);
        fs::remove(outHtml);
    }
}

TEST_CASE("export: docx/pdf baselines are valid containers (structure check)") {
    fs::path base = BASELINE_DIR;
    for (const fs::directory_entry& e :
         fs::directory_iterator(base / "docx")) {
        auto bytes = readFile(e.path());
        CAPTURE(e.path().string());
        CHECK(bytes.size() > 1000);
        CHECK(bytes.rfind("PK", 0) == 0);  // zip container
    }
    for (const fs::directory_entry& e :
         fs::directory_iterator(base / "pdf")) {
        auto bytes = readFile(e.path());
        CAPTURE(e.path().string());
        CHECK(bytes.size() > 1000);
        CHECK(bytes.rfind("%PDF", 0) == 0);
    }
}
