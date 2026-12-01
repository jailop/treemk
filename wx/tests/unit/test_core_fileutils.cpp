#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"

#include <filesystem>
#include <unistd.h>
#include <fstream>

#include "treemk/fileutils.hpp"

using namespace treemk::core;
namespace fs = std::filesystem;

namespace {
struct TempDir {
    fs::path dir;
    TempDir() {
        dir = fs::temp_directory_path() /
              ("treemk-test-" + std::to_string(::getpid()) + "-" +
               std::to_string(counter()++));
        fs::create_directories(dir);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    static int& counter() {
        static int c = 0;
        return c;
    }
};
}  // namespace

TEST_CASE("fileutils: read normalizes CRLF, strips and reports BOM") {
    TempDir t;
    fs::path p = t.dir / "a.md";
    {
        std::ofstream out(p, std::ios::binary);
        out << "\xEF\xBB\xBFline1\r\nline2\n";
    }
    bool bom = false;
    auto text = readTextFile(p.string(), &bom);
    REQUIRE(text.has_value());
    CHECK(bom);
    CHECK(*text == "line1\nline2\n");
}

TEST_CASE("fileutils: read missing file fails gracefully") {
    TempDir t;
    std::string err;
    auto text = readTextFile((t.dir / "nope.md").string(), nullptr, &err);
    CHECK(!text.has_value());
    CHECK(!err.empty());
}

TEST_CASE("fileutils: atomic write round-trips and leaves no temp file") {
    TempDir t;
    fs::path p = t.dir / "sub" / "b.md";
    FileResult r = writeTextFile(p.string(), "hello\nworld\n");
    REQUIRE(r.success);
    bool bom = true;
    auto text = readTextFile(p.string(), &bom);
    REQUIRE(text.has_value());
    CHECK(!bom);
    CHECK(*text == "hello\nworld\n");
    CHECK(!fs::exists(p.string() + ".treemk-tmp"));
}

TEST_CASE("fileutils: write with crlf+bom preserved") {
    TempDir t;
    fs::path p = t.dir / "c.md";
    REQUIRE(writeTextFile(p.string(), "a\nb\n", true, true).success);
    std::ifstream in(p, std::ios::binary);
    std::string raw((std::istreambuf_iterator<char>(in)),
                    std::istreambuf_iterator<char>());
    CHECK(raw.size() == 9);
    // split literals: greedy \x escapes would swallow the following 'a'
    CHECK(raw == std::string("\xEF\xBB" "\xBF" "a\r\nb\r\n", 9));
}

TEST_CASE("fileutils: createFileWithDirectories only when absent") {
    TempDir t;
    fs::path p = t.dir / "x" / "y" / "note.md";
    REQUIRE(createFileWithDirectories(p.string(), "# Note\n\n").success);
    CHECK(fs::exists(p));
    FileResult again = createFileWithDirectories(p.string(), "other");
    CHECK(!again.success);
    CHECK(fs::exists(p));
    std::ifstream in(p);
    std::string content((std::istreambuf_iterator<char>(in)),
                        std::istreambuf_iterator<char>());
    CHECK(content == "# Note\n\n");
}

TEST_CASE("fileutils: name helpers") {
    CHECK(baseName("/a/b/deep note.md") == "deep note");
    CHECK(baseName("v1.2.md") == "v1.2");
    CHECK(fileSuffix("PICK.PNG") == "png");
    CHECK(fileSuffix("noext") == "");
    CHECK(isMarkdownFile("a/b.MD"));
    CHECK(isMarkdownFile("a/b.markdown"));
    CHECK(!isMarkdownFile("a/b.txt"));
    CHECK(isImageFile("img.jpeg"));
    CHECK(!isImageFile("img.pdf"));
}

TEST_CASE("fileutils: listing helpers sorted, dirs/files split") {
    TempDir t;
    fs::create_directories(t.dir / "zeta");
    fs::create_directories(t.dir / "alpha");
    std::ofstream(t.dir / "alpha" / "n.md") << "x";
    std::ofstream(t.dir / "beta.md") << "x";
    std::ofstream(t.dir / "gamma.txt") << "x";
    auto dirs = listSubDirectories(t.dir.string());
    REQUIRE(dirs.size() == 2);
    CHECK(fs::path(dirs[0]).filename() == "alpha");
    auto files = listFilesMatching(t.dir.string(), {"md"});
    REQUIRE(files.size() == 1);
    CHECK(fs::path(files[0]).filename() == "beta.md");
}
