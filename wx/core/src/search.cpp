#include "treemk/search.hpp"

#include <cctype>
#include <string_view>

#include "treemk/regex.hpp"

namespace treemk::core::search {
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

std::string trimAscii(std::string_view s) {
    std::size_t b = 0, e = s.size();
    auto ws = [](unsigned char c) {
        return c == ' ' || c == '\t' || c == '\r';
    };
    while (b < e && ws(static_cast<unsigned char>(s[b]))) ++b;
    while (e > b && ws(static_cast<unsigned char>(s[e - 1]))) --e;
    if (e - b > 160) {
        e = b + 160;
    }
    return std::string(s.substr(b, e - b));
}

}  // namespace

std::size_t lineCount(std::string_view text) {
    std::size_t n = 1;
    for (char c : text) {
        if (c == '\n') {
            ++n;
        }
    }
    return n;
}

std::vector<Hit> searchDocuments(
    const std::vector<std::pair<std::string, std::string>>& docs,
    const std::string& query, const SearchOptions& opts) {
    std::vector<Hit> hits;
    if (query.empty()) {
        return hits;
    }

    Regex re;
    if (opts.regex) {
        std::string pattern = query;
        if (!opts.caseSensitive) {
            pattern = "(?i)" + pattern;
        }
        re = Regex(pattern);
        if (!re.valid()) {
            return hits;
        }
    }
    const std::string needle =
        opts.caseSensitive ? query : lowerAll(query);

    for (const auto& [path, text] : docs) {
        std::size_t lineStart = 0;
        std::size_t lineNo = 0;
        while (lineStart <= text.size()) {
            const std::size_t lineEnd = text.find('\n', lineStart);
            const std::string_view line =
                text.substr(lineStart,
                            lineEnd == std::string::npos
                                ? std::string_view::npos
                                : lineEnd - lineStart);
            bool any = false;
            if (opts.regex) {
                for (const Match& m : re.findAll(line)) {
                    hits.push_back({path, lineNo, m.start(), trimAscii(line)});
                    any = true;
                    if (static_cast<int>(hits.size()) >= opts.maxHits) {
                        return hits;
                    }
                    (void)m;
                    break;  // one hit per line, like the reference dialog
                }
            } else {
                const std::string hay =
                    opts.caseSensitive ? std::string(line) : lowerAll(std::string(line));
                const std::size_t pos = hay.find(needle);
                if (pos != std::string::npos) {
                    hits.push_back({path, lineNo, pos, trimAscii(line)});
                    if (static_cast<int>(hits.size()) >= opts.maxHits) {
                        return hits;
                    }
                }
            }
            (void)any;
            ++lineNo;
            if (lineEnd == std::string::npos) {
                break;
            }
            lineStart = lineEnd + 1;
        }
    }
    return hits;
}

}  // namespace treemk::core::search
