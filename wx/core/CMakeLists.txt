add_library(treemk_core STATIC
  src/slug.cpp
  src/ai.cpp
  src/regex.cpp
  src/markdown.cpp
  src/fileutils.cpp
)
target_include_directories(treemk_core PUBLIC include
  vendor)
target_compile_features(treemk_core PUBLIC cxx_std_17)

find_package(PkgConfig REQUIRED)
pkg_check_modules(PCRE2 REQUIRED IMPORTED_TARGET libpcre2-8)
target_link_libraries(treemk_core PUBLIC PkgConfig::PCRE2)

# core/ is toolkit-free: no wx, no Qt. CI greps sources for both; this target
# also never links a GUI library.
target_sources(treemk_core PRIVATE src/links.cpp)
target_sources(treemk_core PRIVATE src/fuzzy.cpp)
target_sources(treemk_core PRIVATE src/search.cpp)
target_sources(treemk_core PRIVATE src/history.cpp)
target_sources(treemk_core PRIVATE src/images.cpp)
target_sources(treemk_core PRIVATE src/tables.cpp
  src/prerender.cpp)
target_sources(treemk_core PRIVATE src/backlinks.cpp)
target_sources(treemk_core PRIVATE src/predict.cpp)
target_sources(treemk_core PRIVATE src/export.cpp
  src/html.cpp
  src/datetime.cpp)
pkg_check_modules(MD4C REQUIRED IMPORTED_TARGET md4c-html)
target_link_libraries(treemk_core PUBLIC PkgConfig::MD4C)
target_sources(treemk_core PRIVATE src/importqt.cpp)
