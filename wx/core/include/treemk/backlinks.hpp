#pragma once

#include <map>
#include <string>
#include <vector>

// Backlink index (plan S6.4): the O(N) fix over the reference design —
// paths normalized ONCE at build time, target lookup via hash map instead
// of the old per-candidate linear case-insensitive scan.
//
// Input is the forward-link map produced by scanning the workspace:
// file -> raw link targets (names without extension or with, as found by
// core::links extraction). Resolution mirrors docs/specs/links.md §3 step 1
// (sibling-relative) plus basename fallback, but ONLY against the indexed
// file set (that is the old app's behavior for the panel).
namespace treemk::core::backlinks {

class BacklinkIndex {
public:
    // Build from forward links. Keys = absolute file paths.
    void build(const std::map<std::string, std::vector<std::string>>& forward);

    // Files that link TO `file` (absolute path), sorted, deduplicated.
    std::vector<std::string> backlinksOf(const std::string& file) const;

    // Outgoing resolved links FROM `file` (for the forward view, tests).
    std::vector<std::string> forwardsFrom(const std::string& file) const;

    std::size_t fileCount() const { return byNorm_.size(); }

private:
    struct Entry {
        std::string path;        // original absolute path
        std::string norm;        // lowercase normalized
        std::string base;        // lowercase filename-without-ext
        std::string parentNorm;  // normalized directory
    };
    static std::string normalize(const std::string& path);

    std::map<std::string, Entry> byNorm_;  // norm -> entry
    std::map<std::string, std::vector<std::string>> byBase_;  // base -> norms
    std::map<std::string, std::vector<std::string>> back_;    // norm -> srcs
    std::map<std::string, std::vector<std::string>> fwd_;     // norm -> dsts
};

}  // namespace treemk::core::backlinks
