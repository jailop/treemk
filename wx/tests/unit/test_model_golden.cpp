#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "treemk/fileutils.hpp"
#include "treemk/markdown.hpp"

using namespace treemk::core;
namespace fs = std::filesystem;

// Model-level golden snapshots (S3.9). Pixel snapshots need a display
// (Xvfb not installed on the dev box — deviation recorded in plan); these
// lock the *data* that painting consumes: outline, inline spans, link spans.
// Regenerate after intentional behavior changes:
//   GOLDEN_WRITE=1 ./test_model_golden

#ifndef GOLDEN_DIR
#define GOLDEN_DIR "."
#endif

namespace {

std::string render(const std::string& path) {
    auto text = readTextFile(path);
    REQUIRE(text.has_value());
    std::ostringstream out;
    out << "== outline ==\n";
    for (const auto& h : extractOutline(*text)) {
        out << "h" << h.level << " line=" << h.line
            << " slug=" << h.slug << " title=" << h.title << "\n";
    }
    std::size_t pos = 0, lineNo = 0;
    while (pos <= text->size()) {
        const std::size_t nl = text->find('\n', pos);
        // NOTE: must own the substring — a string_view into substr()'s
        // temporary dangles (this exact bug garbled the first goldens).
        const std::string line =
            text->substr(pos,
                         nl == std::string::npos ? std::string::npos
                                                 : nl - pos);
        out << "== line " << lineNo << " ==" << std::endl;
        for (const auto& sp : styledSpans(line)) {
            out << "span kind=" << static_cast<int>(sp.kind)
                << " at " << sp.start << ".." << (sp.start + sp.length)
                << " [" << line.substr(sp.start, sp.length) << "]\n";
        }
        for (const auto& lk : linkSpans(line)) {
            out << "link kind=" << static_cast<int>(lk.kind) << " target="
                << lk.target << " at " << lk.start << ".."
                << (lk.start + lk.length) << "\n";
        }
        out << "== tasks " << lineNo << " ==";
        if (isTaskItem(line)) {
            const TaskItemInfo t = parseTaskItem(line);
            out << " task state='" << t.state << "' content=" << t.content;
        }
        out << std::endl;
        ++lineNo;
        if (nl == std::string::npos) {
            break;
        }
        pos = nl + 1;
    }
    return out.str();
}

std::vector<std::string> goldenDocs() {
    std::vector<std::string> docs;
    for (const fs::directory_entry& e : fs::directory_iterator(GOLDEN_DIR)) {
        if (e.path().extension() == ".md") {
            docs.push_back(e.path().string());
        }
    }
    std::sort(docs.begin(), docs.end());
    return docs;
}

}  // namespace

TEST_CASE("golden: model snapshots match committed expectations") {
    const bool write = std::getenv("GOLDEN_WRITE") != nullptr;
    auto docs = goldenDocs();
    REQUIRE_FALSE(docs.empty());
    for (const std::string& doc : docs) {
        const std::string got = render(doc);
        const std::string expectedPath =
            doc.substr(0, doc.size() - 3) + ".expected.txt";
        if (write) {
            std::ofstream out(expectedPath);
            out << got;
            continue;
        }
        CAPTURE(doc);
        std::ifstream in(expectedPath);
        REQUIRE(in.is_open());
        std::ostringstream ss;
        ss << in.rdbuf();
        CHECK(got == ss.str());
    }
}
