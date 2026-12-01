#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace treemk::core {

// One scored fuzzy hit (tree recursive filter, quick open).
struct FuzzyMatch {
    std::size_t score = 0;  // higher is better; 0 = no match
    std::vector<std::size_t> positions;  // byte offsets into the text
};

// Case-insensitive subsequence match of `query` (UTF-8 code points) inside
// `text`. Bonus for matches at word starts, path separators, and consecutive
// runs; smaller total span preferred. Query longer than text or not a
// subsequence -> score 0.
FuzzyMatch fuzzyMatch(std::string_view query, std::string_view text);

// Sort helper: descending score, then shorter span, then path length, then
// alphabetical — the reference ordering for quick open.
std::vector<std::string> fuzzyFilter(const std::vector<std::string>& paths,
                                     std::string_view query,
                                     std::size_t limit);

}  // namespace treemk::core
