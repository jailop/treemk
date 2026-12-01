#pragma once

#include <optional>
#include <string>
#include <string_view>

// Cache addressing for pre-rendered formulas/diagrams (plan S5/D2). The
// heavy lifting (node subprocess + rasterize) lives in the view layer; this
// module is pure path/key logic so it stays headless-testable.
namespace treemk::core::prerender {

enum class Kind : unsigned char { Tex, Mermaid };

// Tool versions are part of the key so upgrades invalidate the cache.
std::string cacheKey(Kind kind, std::string_view source, bool display,
                     std::string_view toolVersion);

// <cacheRoot>/<key>.png  (raster output)
std::string rasterPath(const std::string& cacheRoot, const std::string& key);
// <cacheRoot>/<key>.svg  (intermediate)
std::string svgPath(const std::string& cacheRoot, const std::string& key);
// <cacheRoot>/<key>.meta — small status file: "ok"/"pending"/"fail"
std::string metaPath(const std::string& cacheRoot, const std::string& key);

bool ready(const std::string& cacheRoot, const std::string& key);
// A "pending" marker older than maxAgeSec is considered stale (crashed
// worker) so the key can be retried. Fresh pending => someone owns it.
bool readPendingMarker(const std::string& cacheRoot, const std::string& key,
                       long maxAgeSec = 60);
void markPending(const std::string& cacheRoot, const std::string& key);
void markOk(const std::string& cacheRoot, const std::string& key);
void markFail(const std::string& cacheRoot, const std::string& key);

// Detect a whole-line $$ block delimiter and inline $...$ spans are in
// core/markdown (LaTeX patterns); here only tool location:
// Find the prerender tool dir: TREEMK_PRERENDER_DIR env, else next to the
// executable, else the source tree path baked in at build time.
std::optional<std::string> findToolDir(std::string_view argv0,
                                       const std::string& bakedInDir);

}  // namespace treemk::core::prerender
