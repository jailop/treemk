#include "treemk/fileutils.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

namespace fs = std::filesystem;

namespace treemk::core {
namespace {

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

std::string errorText(const std::error_code& ec) {
    return ec.message();
}

}  // namespace

std::optional<std::string> readTextFile(const std::string& path, bool* hadBom,
                                        std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) {
            *error = "cannot open " + path;
        }
        return std::nullopt;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    std::string raw = ss.str();

    if (hadBom) {
        *hadBom = raw.size() >= 3 &&
                  static_cast<unsigned char>(raw[0]) == 0xEF &&
                  static_cast<unsigned char>(raw[1]) == 0xBB &&
                  static_cast<unsigned char>(raw[2]) == 0xBF;
        if (*hadBom) {
            raw.erase(0, 3);
        }
    }

    std::string out;
    out.reserve(raw.size());
    for (std::size_t i = 0; i < raw.size(); ++i) {
        char c = raw[i];
        if (c == '\r') {
            if (i + 1 < raw.size() && raw[i + 1] == '\n') {
                ++i;
            }
            out.push_back('\n');
        } else {
            out.push_back(c);
        }
    }
    return out;
}

FileResult writeTextFile(const std::string& path, std::string_view text,
                         bool bom, bool crlf) {
    FileResult result;
    std::error_code ec;
    fs::path target(path);
    if (target.has_parent_path()) {
        fs::create_directories(target.parent_path(), ec);
        if (ec) {
            result.error = "cannot create directory: " + errorText(ec);
            return result;
        }
    }

    std::string data;
    if (bom) {
        data = "\xEF\xBB\xBF";
    }
    if (crlf) {
        data.reserve(data.size() + text.size() + 16);
        for (char c : text) {
            if (c == '\n') {
                data.push_back('\r');
            }
            data.push_back(c);
        }
    } else {
        data.append(text);
    }

    fs::path tmp = target;
    tmp += ".treemk-tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) {
            result.error = "cannot write " + path;
            return result;
        }
        out.write(data.data(), static_cast<std::streamsize>(data.size()));
        out.flush();
        if (!out) {
            result.error = "write failed: " + path;
            fs::remove(tmp, ec);
            return result;
        }
    }
    fs::rename(tmp, target, ec);
    if (ec) {
        fs::remove(tmp, ec);
        result.error = "replace failed: " + errorText(ec);
        return result;
    }
    result.success = true;
    return result;
}

FileResult createFileWithDirectories(const std::string& path,
                                     std::string_view initialContent) {
    FileResult result;
    std::error_code ec;
    if (fs::exists(path, ec)) {
        result.error = "file already exists: " + path;
        return result;
    }
    fs::path target(path);
    if (target.has_parent_path()) {
        fs::create_directories(target.parent_path(), ec);
        if (ec) {
            result.error = "cannot create directory: " + errorText(ec);
            return result;
        }
    }
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        result.error = "cannot create " + path;
        return result;
    }
    out.write(initialContent.data(),
              static_cast<std::streamsize>(initialContent.size()));
    result.success = static_cast<bool>(out);
    if (!result.success) {
        result.error = "write failed: " + path;
    }
    return result;
}

std::string trim(std::string_view s) {
    auto isws = [](unsigned char c) {
        return c == ' ' || c == '\t' || c == '\n' || c == '\r';
    };
    std::size_t b = 0, e = s.size();
    while (b < e && isws(static_cast<unsigned char>(s[b]))) ++b;
    while (e > b && isws(static_cast<unsigned char>(s[e - 1]))) --e;
    return std::string(s.substr(b, e - b));
}

bool ensureDirectoryExists(const std::string& path) {
    std::error_code ec;
    if (fs::is_directory(path, ec)) {
        return true;
    }
    return fs::create_directories(path, ec);
}

bool fileExists(const std::string& path) {
    std::error_code ec;
    return fs::exists(path, ec);
}

std::string absolutePath(const std::string& path) {
    std::error_code ec;
    fs::path abs = fs::weakly_canonical(fs::path(path), ec);
    return ec ? fs::path(path).lexically_normal().string() : abs.string();
}

std::string parentDir(const std::string& path) {
    return fs::path(path).parent_path().string();
}

std::string fileName(const std::string& path) {
    return fs::path(path).filename().string();
}

std::string baseName(const std::string& path) {
    // Strip ONLY the final extension (link resolution compares names like
    // "deep note.md" vs target "deep note"; stem() would also strip an inner
    // dot: "v1.2.md" -> "v1" which breaks basename matching).
    std::string name = fs::path(path).filename().string();
    std::size_t dot = name.rfind('.');
    return dot == std::string::npos ? name : name.substr(0, dot);
}

std::string fileSuffix(const std::string& path) {
    std::string name = fs::path(path).filename().string();
    std::size_t dot = name.rfind('.');
    if (dot == std::string::npos || dot + 1 >= name.size()) {
        return {};
    }
    return lower(name.substr(dot + 1));
}

bool isMarkdownFile(const std::string& path) {
    std::string ext = fileSuffix(path);
    return ext == "md" || ext == "markdown";
}

bool isImageFile(const std::string& path) {
    static const char* kExts[] = {"png",  "jpg", "jpeg", "gif",
                                  "bmp",  "webp", "svg", "ico",
                                  "tiff", "tif"};
    std::string ext = fileSuffix(path);
    for (const char* e : kExts) {
        if (ext == e) {
            return true;
        }
    }
    return false;
}

std::string joinPath(const std::string& a, const std::string& b) {
    if (a.empty()) {
        return b;
    }
    if (b.empty()) {
        return a;
    }
    fs::path joined = fs::path(a) / b;
    return joined.string();
}

std::vector<std::string> listSubDirectories(const std::string& path) {
    std::vector<std::string> out;
    std::error_code ec;
    fs::directory_iterator it(path, fs::directory_options::skip_permission_denied, ec);
    if (ec) {
        return out;
    }
    for (const fs::directory_entry& entry : it) {
        if (entry.is_directory(ec)) {
            out.push_back(entry.path().string());
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<std::string> listFilesMatching(
    const std::string& dir, const std::vector<std::string>& suffixes) {
    std::vector<std::string> out;
    std::error_code ec;
    fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied,
                              ec);
    if (ec) {
        return out;
    }
    for (const fs::directory_entry& entry : it) {
        if (!entry.is_regular_file(ec)) {
            continue;
        }
        std::string ext = lower(entry.path().extension().string());
        if (!ext.empty()) {
            ext.erase(0, 1);
        }
        for (const std::string& suffix : suffixes) {
            if (ext == suffix) {
                out.push_back(entry.path().string());
                break;
            }
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

}  // namespace treemk::core
