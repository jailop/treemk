#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace treemk::core {

// A markdown line that is exactly one image: optional spaces, then
// ![alt](path), then optional spaces. Used by the inline-image block
// renderer (plan S4).
struct ImageBlock {
    bool valid = false;
    std::string alt;
    std::string pathRaw;
    std::size_t start = 0;
    std::size_t length = 0;
};

ImageBlock parseImageBlock(std::string_view line);

// Resolve an image target: literal relative to the current file's directory
// only (links.md §3: no basename search for images). Returns absolute path
// when the file exists, nullopt otherwise.
std::optional<std::string> resolveImagePath(std::string_view pathRaw,
                                            const std::string& currentFile);

// Next free "image_N.png" name given existing directory entries (reference
// pattern ^image_(\d+)\.png$).
std::string nextImageName(const std::vector<std::string>& existing);

}  // namespace treemk::core
