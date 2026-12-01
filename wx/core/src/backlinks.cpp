#include "treemk/backlinks.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>

#include "treemk/fileutils.hpp"
#include "treemk/links.hpp"
#include "treemk/markdown.hpp"

namespace fs = std::filesystem;

namespace treemk::core::backlinks {
namespace {

std::string lowerAll(const std::string& s) {
    std::string out = s;
    for (char& c : out) {
        if (static_cast<unsigned char>(c) < 0x80) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
    }
    return out;
}

std::string stripExt(const std::string& name) {
    const std::size_t dot = name.rfind('.');
    return dot == std::string::npos ? name : name.substr(0, dot);
}

}  // namespace

std::string BacklinkIndex::normalize(const std::string& path) {
    std::error_code ec;
    std::string p = fs::path(path).lexically_normal().string();
    return lowerAll(p);
}

void BacklinkIndex::build(
    const std::map<std::string, std::vector<std::string>>& forward) {
    byNorm_.clear();
    byBase_.clear();
    back_.clear();
    fwd_.clear();

    // Pass 1: normalize every indexed file ONCE (the old app re-canonicalized
    // inside nested loops — the O(N^2)/syscall flaw fixed by design).
    for (const auto& [file, targets] : forward) {
        Entry e;
        e.path = file;
        e.norm = normalize(file);
        e.base = lowerAll(stripExt(fs::path(file).filename().string()));
        e.parentNorm = fs::path(e.norm).parent_path().string();
        byNorm_[e.norm] = e;
        byBase_[e.base].push_back(e.norm);
    }

    // Pass 2: resolve each forward target against the index by hash lookup.
    for (const auto& [file, targets] : forward) {
        const Entry& src = byNorm_[normalize(file)];
        for (const std::string& raw : targets) {
            std::string target = trim(raw);
            if (target.empty() || isExternalUrl(target)) {
                continue;
            }
            const std::string filePart =
                links::parseLinkTarget(target).file.empty()
                    ? target
                    : links::parseLinkTarget(target).file;
            if (filePart.empty()) {
                continue;  // anchor-only link: same file
            }

            std::string hit;
            // 1. sibling-relative exact candidates (.md/.markdown/plain)
            for (const char* ext : {".md", ".markdown", ""}) {
                std::string cand = src.parentNorm + "/" +
                                   lowerAll(fs::path(filePart).lexically_normal().string()) + ext;
                auto it = byNorm_.find(cand);
                if (it != byNorm_.end()) {
                    hit = it->first;
                    break;
                }
            }
            // 2. base-name match against the index (unique hit only; a
            //    collision resolves like links.md step ordering: shortest
            //    path wins, deterministic tie-break by path).
            if (hit.empty()) {
                const std::string base =
                    lowerAll(stripExt(fs::path(filePart).filename().string()));
                auto it = byBase_.find(base);
                if (it != byBase_.end() && !it->second.empty()) {
                    std::vector<std::string> cands = it->second;
                    std::sort(cands.begin(), cands.end(),
                              [](const std::string& a, const std::string& b) {
                                  if (a.size() != b.size()) {
                                      return a.size() < b.size();
                                  }
                                  return a < b;
                              });
                    hit = cands.front();
                }
            }
            if (!hit.empty()) {
                back_[hit].push_back(src.norm);
                fwd_[src.norm].push_back(hit);
            }
        }
    }

    // Dedup + sort both directions.
    for (auto& [k, v] : back_) {
        std::sort(v.begin(), v.end());
        v.erase(std::unique(v.begin(), v.end()), v.end());
    }
    for (auto& [k, v] : fwd_) {
        std::sort(v.begin(), v.end());
        v.erase(std::unique(v.begin(), v.end()), v.end());
    }
}

std::vector<std::string> BacklinkIndex::backlinksOf(
    const std::string& file) const {
    auto it = back_.find(normalize(file));
    if (it == back_.end()) {
        return {};
    }
    std::vector<std::string> out;
    out.reserve(it->second.size());
    for (const std::string& norm : it->second) {
        auto e = byNorm_.find(norm);
        out.push_back(e != byNorm_.end() ? e->second.path : norm);
    }
    return out;
}

std::vector<std::string> BacklinkIndex::forwardsFrom(
    const std::string& file) const {
    auto it = fwd_.find(normalize(file));
    if (it == fwd_.end()) {
        return {};
    }
    std::vector<std::string> out;
    out.reserve(it->second.size());
    for (const std::string& norm : it->second) {
        auto e = byNorm_.find(norm);
        out.push_back(e != byNorm_.end() ? e->second.path : norm);
    }
    return out;
}

}  // namespace treemk::core::backlinks
