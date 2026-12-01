#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"

#include <filesystem>
#include <fstream>

#include "treemk/prerender.hpp"

using namespace treemk::core::prerender;
namespace fs = std::filesystem;

TEST_CASE("prerender: key stable + inputs matter") {
    auto k1 = cacheKey(Kind::Tex, "\\alpha", true, "mj3.2.2");
    auto k2 = cacheKey(Kind::Tex, "\\alpha", true, "mj3.2.2");
    CHECK(k1 == k2);
    CHECK(k1.size() == 16);
    CHECK(cacheKey(Kind::Tex, "\\alpha", false, "mj3.2.2") != k1);
    CHECK(cacheKey(Kind::Mermaid, "\\alpha", true, "mj3.2.2") != k1);
    CHECK(cacheKey(Kind::Tex, "\\beta", true, "mj3.2.2") != k1);
    CHECK(cacheKey(Kind::Tex, "\\alpha", true, "mj3.3.0") != k1);
}

TEST_CASE("prerender: ready/failed transitions") {
    fs::path tmp = fs::temp_directory_path() / "treemk-prerender-test";
    fs::remove_all(tmp);
    std::string root = tmp.string();
    const std::string key = "deadbeefcafebabe";
    CHECK_FALSE(ready(root, key));
    markPending(root, key);
    CHECK_FALSE(ready(root, key));  // pending not ready
    // raster missing still not ready even with ok meta
    markOk(root, key);
    CHECK_FALSE(ready(root, key));
    std::ofstream(rasterPath(root, key)) << "png";
    CHECK(ready(root, key));
    markFail(root, key);
    CHECK_FALSE(ready(root, key));
    fs::remove_all(tmp);
}

TEST_CASE("prerender: findToolDir via env") {
    fs::path tmp = fs::temp_directory_path() / "treemk-tool-dir";
    fs::create_directories(tmp);
    std::ofstream(tmp / "tex2svg.mjs") << "//stub";
    setenv("TREEMK_PRERENDER_DIR", tmp.string().c_str(), 1);
    auto found = findToolDir("", "");
    REQUIRE(found.has_value());
    CHECK(fs::path(*found) == fs::canonical(tmp));
    unsetenv("TREEMK_PRERENDER_DIR");
    fs::remove_all(tmp);
}
