#include "treemk/importqt.hpp"

#include <cctype>

namespace treemk::core::importqt {
namespace {

int hexVal(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

// QSettings INI escapes some bytes as %XX.
std::string unescape(const std::string& in) {
    std::string out;
    for (std::size_t i = 0; i < in.size(); ++i) {
        if (in[i] == '%' && i + 2 < in.size()) {
            const int h = hexVal(in[i + 1]);
            const int l = hexVal(in[i + 2]);
            if (h >= 0 && l >= 0) {
                out.push_back(static_cast<char>(h * 16 + l));
                i += 2;
                continue;
            }
        }
        out.push_back(in[i]);
    }
    return out;
}

std::string trimBoth(const std::string& s) {
    std::size_t b = 0, e = s.size();
    while (b < e && std::isspace(static_cast<unsigned char>(s[b]))) {
        ++b;
    }
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) {
        --e;
    }
    return s.substr(b, e - b);
}

std::string unquote(const std::string& s) {
    if (s.size() >= 2 && s.front() == '"' && s.back() == '"') {
        return s.substr(1, s.size() - 2);
    }
    return s;
}

bool isTypedMarker(const std::string& v) {
    // @ByteArray(...), @DateTime(...), @Variant(...), @Invalid(...) etc.
    return !v.empty() && v.front() == '@';
}

}  // namespace

std::vector<KeyValue> parse(const std::string& text) {
    std::vector<KeyValue> out;
    std::string section;  // "" = no section (treat keys as given)
    std::size_t pos = 0;
    while (pos < text.size()) {
        std::size_t nl = text.find('\n', pos);
        const std::size_t end = nl == std::string::npos ? text.size() : nl;
        // NOTE: std::string_view(text) — text.substr() would create a
        // temporary string whose view would dangle.
        const std::string_view line =
            std::string_view(text).substr(pos, end - pos);
        pos = end + 1;
        std::string t = trimBoth(std::string(line));
        if (t.empty() || t.front() == ';' || t.front() == '#') {
            continue;
        }
        if (t.front() == '[' && t.back() == ']') {
            section = trimBoth(t.substr(1, t.size() - 2));
            continue;
        }
        const std::size_t eq = t.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        std::string key = trimBoth(t.substr(0, eq));
        std::string value = unquote(trimBoth(t.substr(eq + 1)));
        const bool rawHasSlash = key.find('/') != std::string::npos;
        key = unescape(key);
        if (isTypedMarker(value)) {
            continue;  // Qt blob types never port (keys.md importer rules)
        }
        // QSettings INI layout: [General] holds bare top-level keys (their
        // %2F escapes already give the full path); any other section prefixes
        // its keys unless the raw key already carried a real '/'.
        if (!section.empty() && section != "General" && !rawHasSlash) {
            key = section + "/" + key;
        }
        out.push_back({key, std::move(value)});
    }
    return out;
}

bool skipKey(const std::string& key) {
    static const char* kSkip[] = {
        "mainSplitter",   // QByteArray sizes
        "pos", "size", "geometry", "state",  // window blobs
        "previewTheme",   // superseded by appearance/previewColorScheme
        "Max", "min", "order", "href", "id", "isLink", "prompt",
    };
    for (const char* s : kSkip) {
        if (key == s) {
            return true;
        }
        const std::string suffix = std::string("/") + s;
        if (key.size() > suffix.size() &&
            key.compare(key.size() - suffix.size(), suffix.size(), suffix) ==
                0) {
            return true;
        }
    }
    return false;
}

}  // namespace treemk::core::importqt
