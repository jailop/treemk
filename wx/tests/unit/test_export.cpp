#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"

#include "treemk/export.hpp"

using namespace treemk::core::exportpipeline;

namespace {
std::string join(const std::vector<std::string>& v) {
    std::string s;
    for (const std::string& x : v) {
        s += x;
        s += " ";
    }
    return s;
    }
}  // namespace

// Mirrors tests/baselines/export/args.md (captured from v0.2-final).
TEST_CASE("export: argv matches baselines/export/args.md") {
    CHECK(join(htmlArgs("in.md", "out.html", false).argv) ==
          "pandoc in.md -o out.html --standalone --mathjax ");
    CHECK(join(htmlArgs("in.md", "out.html", true).argv) ==
          "pandoc in.md -o out.html --standalone --mathjax --filter "
          "mermaid-filter ");
    CHECK(join(pdfArgs("in.md", "out.pdf", false).argv) ==
          "pandoc in.md -o out.pdf --pdf-engine=xelatex ");
    CHECK(join(pdfArgs("in.md", "out.pdf", true).argv) ==
          "pandoc in.md --filter mermaid-filter -o out.pdf "
          "--pdf-engine=xelatex ");
    CHECK(join(docxArgs("in.md", "out.docx", true).argv) ==
          "pandoc in.md --filter mermaid-filter -o out.docx ");
    CHECK(htmlArgs("a", "b", false).timeoutSec == 30);
    CHECK(pdfArgs("a", "b", false).timeoutSec == 60);
}

TEST_CASE("export: default output paths") {
    CHECK(defaultOutput("/a/b/note.md", ".html") == "/a/b/note.html");
    CHECK(defaultOutput("plain", ".pdf") == "plain.pdf");
    CHECK(defaultOutput("/x/y/archive.tar.md", ".docx") ==
          "/x/y/archive.tar.docx");
}
