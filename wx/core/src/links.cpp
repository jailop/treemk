#include "treemk/links.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>

#include "treemk/fileutils.hpp"
#include "treemk/slug.hpp"

namespace fs = std::filesystem;

namespace treemk::core::links {
namespace {

const char* kExts[] = {".md", ".markdown", ""};

std::string lowerAscii(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

bool withinHome(const std::string& path, const std::string& home) {
    const std::string canon = absolutePath(path);
    const std::string canonHome = absolutePath(home);
    return canon.rfind(canonHome, 0) == 0;
}

bool searchInDirectory(const fs::path& dir, const std::string& targetBase,
                       int depth, int maxDepth, const ResolveOptions& opts,
                       std::string& out) {
    if (depth > maxDepth) {
        return false;
    }
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) {
        return false;
    }
    if (opts.enforceHomeBoundary &&
        !withinHome(dir.string(), opts.homeDir)) {
        return false;
    }

    std::vector<fs::path> files;
    std::vector<fs::path> dirs;
    for (fs::directory_iterator it(dir,
                                   fs::directory_options::skip_permission_denied,
                                   ec);
         !ec && it != fs::directory_iterator(); ++it) {
        if (it->is_regular_file(ec)) {
            std::string ext = lowerAscii(fs::path(it->path()).extension().string());
            if (ext == ".md" || ext == ".markdown") {
                files.push_back(it->path());
            }
        } else if (it->is_directory(ec)) {
            dirs.push_back(it->path());
        }
    }
    std::sort(files.begin(), files.end());
    std::sort(dirs.begin(), dirs.end());

    for (const fs::path& f : files) {
        if (lowerAscii(baseName(f.string())) == targetBase) {
            out = f.string();
            return true;
        }
    }
    for (const fs::path& d : dirs) {
        if (searchInDirectory(d, targetBase, depth + 1, maxDepth, opts, out)) {
            return true;
        }
    }
    return false;
}

}  // namespace

bool isExternal(std::string_view url) {
    return url.find("://") != std::string_view::npos ||
           url.rfind("mailto:", 0) == 0;
}

AnchorTarget parseLinkTarget(std::string_view link) {
    AnchorTarget t;
    const std::size_t hash = link.find('#');
    if (hash == 0) {
        t.internalOnly = true;
        t.anchor = headingSlug(std::string(link.substr(1)));
    } else if (hash != std::string_view::npos) {
        t.file = std::string(link.substr(0, hash));
        t.anchor = headingSlug(std::string(link.substr(hash + 1)));
    } else {
        t.file = std::string(link);
    }
    return t;
}

std::optional<std::string> resolveWikiTarget(std::string_view link,
                                             const std::string& currentFile,
                                             const ResolveOptions& opts) {
    const std::string target(link.substr(0, link.find('#')));
    if (target.empty()) {
        return std::nullopt;  // anchor-only: internal jump, not a file
    }
    fs::path currentDir = fs::path(currentFile).parent_path();
    const std::string base = lowerAscii(trim(target));

    for (int depth = 0; depth <= opts.searchDepth; ++depth) {
        if (depth == 0) {
            for (const char* ext : kExts) {
                fs::path cand = currentDir / (trim(target) + ext);
                std::error_code ec;
                if (fs::exists(cand, ec)) {
                    return cand.string();
                }
            }
            std::string found;
            if (searchInDirectory(currentDir, base, 0, opts.searchDepth, opts,
                                  found)) {
                return found;
            }
        } else {
            std::error_code ec;
            fs::path parent = currentDir.parent_path();
            if (parent == currentDir || parent.empty()) {
                break;
            }
            currentDir = parent;
            if (opts.enforceHomeBoundary &&
                !withinHome(currentDir.string(), opts.homeDir)) {
                break;
            }
            for (const std::string& entry : listSubDirectories(currentDir.string())) {
                std::string found;
                if (searchInDirectory(entry, base, 0, opts.searchDepth, opts,
                                      found)) {
                    return found;
                }
            }
        }
    }
    return std::nullopt;
}

std::optional<std::string> resolveRelativeFirst(std::string_view link,
                                                const std::string& currentFile,
                                                const ResolveOptions& opts) {
    const AnchorTarget parsed = parseLinkTarget(link);
    if (parsed.internalOnly) {
        return std::nullopt;
    }
    const std::string file = trim(parsed.file);
    if (file.empty()) {
        return std::nullopt;
    }
    fs::path raw(file);
    std::error_code ec;
    if (raw.is_absolute()) {
        return fs::exists(raw, ec) ? std::optional{raw.string()}
                                   : std::nullopt;
    }
    fs::path relative = fs::path(currentFile).parent_path() / raw;
    if (fs::exists(relative, ec)) {
        return relative.lexically_normal().string();
    }
    if (raw.extension().empty()) {
        fs::path withMd = relative;
        withMd += ".md";
        if (fs::exists(withMd, ec)) {
            return withMd.string();
        }
        return resolveWikiTarget(file, currentFile, opts);
    }
    return std::nullopt;
}

std::string initialFileContent(std::string_view displayText,
                                const std::string& path) {
    std::string title(trim(displayText));
    if (title.empty()) {
        title = baseName(path);
    }
    if (title.empty()) {
        return "\n";
    }
    return "# " + title + "\n\n";
}

}  // namespace treemk::core::links
