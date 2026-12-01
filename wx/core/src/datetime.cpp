#include "treemk/datetime.hpp"

namespace treemk::core::dt {

std::string toStrftime(std::string_view f) {
    std::string out;
    out.reserve(f.size() + 8);
    std::size_t i = 0;
    while (i < f.size()) {
        const char c = f[i];
        if (c == '\'') {
            // literal section until closing quote; '' = one quote
            if (i + 1 < f.size() && f[i + 1] == '\'') {
                out += "''";  // strftime: '' is a literal quote
                i += 2;
                continue;
            }
            ++i;
            while (i < f.size() && f[i] != '\'') {
                out += f[i];
                ++i;
            }
            if (i < f.size()) {
                ++i;
            }
            continue;
        }
        // longest-token match
        auto eat = [&](std::string_view tok, const char* repl) {
            if (f.substr(i).rfind(tok, 0) == 0) {
                out += repl;
                i += tok.size();
                return true;
            }
            return false;
        };
        if (eat("yyyy", "%Y")) continue;
        if (eat("yy", "%y")) continue;
        if (eat("MMMM", "%B")) continue;
        if (eat("MMM", "%b")) continue;
        if (eat("MM", "%m")) continue;
        if (eat("dd", "%d")) continue;
        if (eat("HH", "%H")) continue;
        if (eat("hh", "%I")) continue;
        if (eat("mm", "%M")) continue;
        if (eat("ss", "%S")) continue;
        out += c;
        ++i;
    }
    return out;
}

}  // namespace treemk::core::dt
