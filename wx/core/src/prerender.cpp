#include "treemk/prerender.hpp"

#include <cstdio>
#include <filesystem>
#include <chrono>
#include <fstream>

#include "treemk/slug.hpp"  // reuse FNV-free stable hashing approach below

namespace fs = std::filesystem;

namespace treemk::core::prerender {
namespace {

// FNV-1a 64 over the exact key string; hex-encoded.
std::string fnvHex(const std::string& s) {
    std::uint64_t h = 1469598103934665603ULL;
    for (unsigned char c : s) {
        h = (h ^ c) * 1099511628211ULL;
    }
    char buf[17];
    std::snprintf(buf, sizeof buf, "%016llx",
                  static_cast<unsigned long long>(h));
    return buf;
}

void writeStatus(const std::string& path, const char* status) {
    std::error_code ec;
    if (path.empty()) {
        return;
    }
    fs::create_directories(fs::path(path).parent_path(), ec);
    std::ofstream out(path, std::ios::trunc);
    out << status;
}

std::string readStatus(const std::string& path) {
    std::ifstream in(path);
    if (!in) {
        return {};
    }
    std::string s;
    std::getline(in, s);
    return s;
}

}  // namespace

std::string cacheKey(Kind kind, std::string_view source, bool display,
                     std::string_view toolVersion) {
    std::string raw;
    raw.reserve(source.size() + 32);
    raw += kind == Kind::Tex ? "tex|" : "mmd|";
    raw += display ? "d|" : "i|";
    raw += toolVersion;
    raw += "|";
    raw += source;
    return fnvHex(raw);
}

std::string rasterPath(const std::string& root, const std::string& key) {
    return root + "/" + key + ".png";
}
std::string svgPath(const std::string& root, const std::string& key) {
    return root + "/" + key + ".svg";
}
std::string metaPath(const std::string& root, const std::string& key) {
    return root + "/" + key + ".meta";
}

bool ready(const std::string& root, const std::string& key) {
    std::error_code ec;
    return !root.empty() && fs::exists(rasterPath(root, key), ec) &&
           readStatus(metaPath(root, key)) == "ok";
}

bool readPendingMarker(const std::string& root, const std::string& key,
                       long maxAgeSec) {
    if (readStatus(metaPath(root, key)) != "pending") {
        return false;
    }
    std::error_code ec;
    auto ftime = fs::last_write_time(metaPath(root, key), ec);
    if (ec) {
        return true;  // treat unknown as fresh pending
    }
    const auto age = std::chrono::duration_cast<std::chrono::seconds>(
                         fs::file_time_type::clock::now() - ftime)
                         .count();
    return age < maxAgeSec;
}

void markPending(const std::string& root, const std::string& key) {
    writeStatus(metaPath(root, key), "pending");
}
void markOk(const std::string& root, const std::string& key) {
    writeStatus(metaPath(root, key), "ok");
}
void markFail(const std::string& root, const std::string& key) {
    writeStatus(metaPath(root, key), "fail");
}

std::optional<std::string> findToolDir(std::string_view argv0,
                                       const std::string& bakedInDir) {
    if (const char* env = std::getenv("TREEMK_PRERENDER_DIR");
        env && fs::is_directory(env)) {
        return std::string(env);
    }
    std::error_code ec;
    if (!bakedInDir.empty() && fs::is_directory(bakedInDir, ec)) {
        return bakedInDir;
    }
    if (!argv0.empty()) {
        fs::path exe = fs::weakly_canonical(fs::path(argv0), ec);
        for (int up = 0; up < 4 && !exe.empty(); ++up) {
            fs::path cand = exe.parent_path();
            for (const fs::path& rel :
                 {fs::path("tools/prerender"), fs::path("../tools/prerender"),
                  fs::path("../share/treemk/prerender")}) {
                fs::path full = (cand / rel).lexically_normal();
                if (fs::is_directory(full, ec) &&
                    fs::exists(full / "tex2svg.mjs", ec)) {
                    return full.string();
                }
            }
            exe = cand;
        }
    }
    return std::nullopt;
}

}  // namespace treemk::core::prerender
