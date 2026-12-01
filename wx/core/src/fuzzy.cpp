#include "treemk/fuzzy.hpp"

#include <algorithm>
#include <cctype>

namespace treemk::core {
namespace {

struct Cp {
    std::size_t byte;
    unsigned int value;
};

std::vector<Cp> decode(std::string_view s) {
    std::vector<Cp> out;
    for (std::size_t i = 0; i < s.size();) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        unsigned int cp = c;
        std::size_t len = 1;
        if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) {
            cp = ((c & 0x1Fu) << 6) | (s[i + 1] & 0x3Fu);
            len = 2;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) {
            cp = ((c & 0x0Fu) << 12) | ((s[i + 1] & 0x3Fu) << 6) |
                 (s[i + 2] & 0x3Fu);
            len = 3;
        } else if ((c & 0xF8) == 0xF0 && i + 3 < s.size()) {
            cp = ((c & 0x07u) << 18) | ((s[i + 1] & 0x3Fu) << 12) |
                 ((s[i + 2] & 0x3Fu) << 6) | (s[i + 3] & 0x3Fu);
            len = 4;
        } else if (c >= 0x80 && c < 0xC0) {  // stray continuation
            len = 1;
            cp = c;
        }
        out.push_back({i, cp});
        i += len;
    }
    return out;
}

bool isWordStart(const std::string& text, std::size_t byte) {
    if (byte == 0) {
        return true;
    }
    char prev = text[byte - 1];
    return prev == '/' || prev == '_' || prev == '-' || prev == ' ' ||
           prev == '.';
}

}  // namespace

FuzzyMatch fuzzyMatch(std::string_view query, std::string_view text) {
    FuzzyMatch best;
    const std::string textStr(text);
    auto qCps = decode(query);
    auto tCps = decode(text);
    if (qCps.empty()) {
        best.score = 1;
        return best;
    }
    if (qCps.size() > tCps.size()) {
        return best;
    }

    // Greedy earliest match + refinement: try every placement of the first
    // query character; for each, greedily match the rest, score, keep best.
    auto eqCi = [](unsigned int a, unsigned int b) {
        if (a == b) {
            return true;
        }
        return a < 0x80 && b < 0x80 &&
               std::tolower(static_cast<unsigned char>(a)) ==
                   std::tolower(static_cast<unsigned char>(b));
    };

    const unsigned int q0 = qCps[0].value;
    for (std::size_t start = 0; start + qCps.size() <= tCps.size(); ++start) {
        if (!eqCi(tCps[start].value, q0)) {
            continue;
        }
        std::vector<std::size_t> pos;
        pos.push_back(start);
        std::size_t t = start + 1;
        bool ok = true;
        for (std::size_t qi = 1; qi < qCps.size(); ++qi) {
            unsigned int q = qCps[qi].value;
            bool found = false;
            for (; t < tCps.size(); ++t) {
                if (eqCi(tCps[t].value, q)) {
                    pos.push_back(t);
                    ++t;
                    found = true;
                    break;
                }
            }
            if (!found) {
                ok = false;
                break;
            }
        }
        if (!ok) {
            continue;
        }
        std::size_t score = 100;
        std::size_t span = pos.back() - pos.front() + 1;
        for (std::size_t k = 0; k < pos.size(); ++k) {
            const std::size_t byte = tCps[pos[k]].byte;
            if (isWordStart(textStr, byte)) {
                score += 25;
            }
            if (k > 0 && pos[k] == pos[k - 1] + 1) {
                score += 10;  // consecutive
            }
        }
        score = score > span ? score - span : 1;
        if (pos.front() == 0) {
            score += 40;  // anchor at string start (strongest intent)
        } else {
            const std::size_t base = textStr.find_last_of('/');
            if (base != std::string::npos &&
                pos.front() == (base == textStr.size() - 1
                                    ? base
                                    : base + 1)) {
                score += 25;  // anchor at basename start
            }
        }
        if (score > best.score) {
            best.score = score;
            best.positions.clear();
            for (std::size_t p : pos) {
                best.positions.push_back(tCps[p].byte);
            }
        }
    }
    return best;
}

std::vector<std::string> fuzzyFilter(const std::vector<std::string>& paths,
                                     std::string_view query,
                                     std::size_t limit) {
    struct Row {
        std::string path;
        std::size_t score;
    };
    std::vector<Row> rows;
    rows.reserve(paths.size());
    for (const std::string& p : paths) {
        const FuzzyMatch m = fuzzyMatch(query, p);
        if (m.score > 0) {
            rows.push_back({p, m.score});
        }
    }
    std::stable_sort(rows.begin(), rows.end(),
                     [](const Row& a, const Row& b) {
                         return a.score > b.score;
                     });
    std::vector<std::string> out;
    for (const Row& r : rows) {
        out.push_back(r.path);
        if (out.size() >= limit) {
            break;
        }
    }
    return out;
}

}  // namespace treemk::core
