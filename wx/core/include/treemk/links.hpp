#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Wiki/markdown link resolution per docs/specs/links.md. Pure std::filesystem
// logic — no wx, no Qt. The baseline fixture
// tests/baselines/links/link-resolution.json is replayed against this API in
// tests (baselines are reference data, not build inputs).
namespace treemk::core::links {

struct AnchorTarget {
    std::string file;    // resolved path (empty when internalOnly)
    std::string anchor;  // slug
    bool internalOnly = false;
};

// Split "file#anchor" / "#anchor" / "file" (anchor slugged per links.md §1).
AnchorTarget parseLinkTarget(std::string_view link);

struct ResolveOptions {
    int searchDepth = 2;           // workspace/linkSearchDepth
    bool enforceHomeBoundary = true;
    std::string homeDir;           // required when enforceHomeBoundary
};

// Resolve wiki target `link` (no extension implied) from file `currentFile`
// (absolute path). Returns absolute path or nullopt (create-on-missing).
std::optional<std::string> resolveWikiTarget(std::string_view link,
                                             const std::string& currentFile,
                                             const ResolveOptions& opts = {});

// Resolve markdown-link target: literal relative path first (with .md/.markdown
// fallback when no suffix), then the wiki search steps. Absolute links pass
// through when they exist.
std::optional<std::string> resolveRelativeFirst(std::string_view link,
                                                const std::string& currentFile,
                                                const ResolveOptions& opts = {});

// External URL check (http(s):// or mailto:).
bool isExternal(std::string_view url);

// Default content for create-on-missing (links.md §4).
std::string initialFileContent(std::string_view displayText,
                               const std::string& path);

}  // namespace treemk::core::links
