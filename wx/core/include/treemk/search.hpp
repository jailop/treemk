#pragma once

#include <string>
#include <utility>
#include <vector>

namespace treemk::core::search {

struct Hit {
    std::string path;
    std::size_t line = 0;      // 0-based
    std::size_t column = 0;    // byte offset in line
    std::string snippet;       // trimmed line text
};

struct SearchOptions {
    bool caseSensitive = false;
    bool regex = false;        // PCRE2; invalid patterns yield no hits
    int maxHits = 1000;
    int contextNoneKeep = 1;   // snippet max length guard (unused knob)
};

// Literal substring search over in-memory documents (caller handles I/O and
// file walking — keeps this pure + testable). Returns hits in input order.
std::vector<Hit> searchDocuments(const std::vector<std::pair<std::string,
                                                              std::string>>& docs,
                                 const std::string& query,
                                 const SearchOptions& opts = {});

// Count lines helper for callers building fixtures.
std::size_t lineCount(std::string_view text);

}  // namespace treemk::core::search
