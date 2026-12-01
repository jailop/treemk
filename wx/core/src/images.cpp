#include "treemk/images.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>

#include "treemk/fileutils.hpp"
#include "treemk/links.hpp"
#include "treemk/markdown.hpp"

namespace fs = std::filesystem;

namespace treemk::core {

ImageBlock parseImageBlock(std::string_view line) {
    ImageBlock out;
    // Own the buffer: trim() returns std::string; a string_view into its
    // temporary would dangle.
    const std::string trimmed = trim(line);
    if (trimmed.empty() || trimmed[0] != '!') {
        return out;
    }
    std::vector<MarkdownLinkInfo> links = parseMarkdownLinks(trimmed);
    if (links.size() != 1 || !links[0].isImage) {
        return out;
    }
    const MarkdownLinkInfo& only = links.front();
    const std::size_t before = only.start;
    const std::size_t after = trimmed.size() - (only.start + only.length);
    const auto spaces = [&](std::size_t n, std::size_t offset) {
        for (std::size_t i = 0; i < n; ++i) {
            char c = trimmed[offset + i];
            if (c != ' ' && c != '\t') {
                return false;
            }
        }
        return true;
    };
    if (!spaces(before, 0) || !spaces(after, trimmed.size() - after)) {
        return out;
    }
    out.valid = true;
    out.alt = only.text;
    out.pathRaw = only.url;
    out.start = line.find('!');
    out.length = only.length;
    return out;
}

std::optional<std::string> resolveImagePath(std::string_view pathRaw,
                                            const std::string& currentFile) {
    std::string target = trim(pathRaw);
    if (target.empty() || isExternalUrl(target)) {
        return std::nullopt;  // network images not fetched (S4 scope)
    }
    std::size_t frag = target.find('#');
    if (frag != std::string::npos) {
        target.erase(frag);
    }
    // GFM optional title: ![alt](path "Title") — strip a trailing balanced
    // quoted/parenthesised token preceded by whitespace, so the literal
    // path resolves. Handles spaced paths: "a b.png \"T\"".
    {
        const std::string t = trim(target);
        struct Pair { char open; char close; };
        const Pair pairs[] = {{'"', '"'}, {'\'', '\''}, {'(', ')'}};
        for (const Pair& pr : pairs) {
            if (t.empty() || t.back() != pr.close) {
                continue;
            }
            const std::size_t open = t.rfind(pr.open, t.size() - 2);
            if (open == std::string::npos || open == 0) {
                continue;
            }
            if (t[open - 1] == ' ' || t[open - 1] == '\t') {
                target = trim(t.substr(0, open - 1));
                break;
            }
        }
    }
    if (fs::path(target).is_absolute()) {
        std::error_code ec;
        if (fs::exists(target, ec)) {
            return target;
        }
        return std::nullopt;
    }
    fs::path base = fs::path(currentFile).parent_path();
    fs::path cand = (base / target).lexically_normal();
    std::error_code ec;
    if (fs::exists(cand, ec)) {
        return cand.string();
    }
    return std::nullopt;
}

std::string nextImageName(const std::vector<std::string>& existing) {
    // "image_(\d+)\.png" (case-insensitive), scanned manually: the C++
    // std::regex flavor in this toolchain is finicky about \d/icase.
    int maxN = 0;
    for (const std::string& e : existing) {
        std::string base = fs::path(e).filename().string();
        auto lower = [](std::string x) {
            for (char& c : x) {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            return x;
        };
        const std::string lb = lower(base);
        if (lb.rfind("image_", 0) != 0 ||
            lb.size() < 11 || lb.compare(lb.size() - 4, 4, ".png") != 0) {
            continue;
        }
        const std::string digits = lb.substr(6, lb.size() - 10);
        bool ok = !digits.empty();
        for (char c : digits) {
            ok = ok && std::isdigit(static_cast<unsigned char>(c));
        }
        if (ok) {
            maxN = std::max(maxN, std::stoi(digits));
        }
    }
    return "image_" + std::to_string(maxN + 1) + ".png";
}

}  // namespace treemk::core
