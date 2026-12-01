#include "treemk/slug.hpp"

#include <cctype>
#include <string>

namespace treemk::core {
namespace {

bool isWordByte(unsigned char c) {
    return std::isalnum(c) != 0 || c == '_';
}

bool isSpaceByte(unsigned char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' ||
           c == '\f';
}

std::string trim(const std::string& s) {
    std::size_t b = 0;
    std::size_t e = s.size();
    while (b < e && isSpaceByte(static_cast<unsigned char>(s[b]))) ++b;
    while (e > b && isSpaceByte(static_cast<unsigned char>(s[e - 1]))) --e;
    return s.substr(b, e - b);
}

}  // namespace

std::string headingSlug(const std::string& heading) {
    std::string out;
    bool pendingDash = false;
    for (char raw : heading) {
        const unsigned char c = static_cast<unsigned char>(raw);
        if (isSpaceByte(c)) {
            if (!out.empty()) pendingDash = true;
            continue;
        }
        if (c < 0x80 && !isWordByte(c) && c != '-') {
            continue;  // strip punctuation
        }
        if (pendingDash) {
            out.push_back('-');
            pendingDash = false;
        }
        if (c < 0x80) {
            out.push_back(static_cast<char>(std::tolower(c)));
        } else {
            out.push_back(raw);  // UTF-8 continuation/lead bytes pass through
        }
    }
    while (!out.empty() && out.front() == '-') out.erase(out.begin());
    while (!out.empty() && out.back() == '-') out.pop_back();
    return out;
}

}  // namespace treemk::core
