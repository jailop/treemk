#include "ui/editor/Layout.hpp"

namespace treemk::ui {
namespace {

bool isContinuation(unsigned char c) {
    return (c & 0xC0) == 0x80;
}

}  // namespace

std::size_t codepointIndexOf(std::string_view text, std::size_t byteOffset) {
    std::size_t cp = 0;
    for (std::size_t i = 0; i < byteOffset && i < text.size(); ++i) {
        if (!isContinuation(static_cast<unsigned char>(text[i]))) {
            ++cp;
        }
    }
    return cp;
}

std::size_t byteOffsetOfCodepoint(std::string_view text, std::size_t cp) {
    if (cp == 0) {
        return 0;
    }
    std::size_t seen = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (!isContinuation(static_cast<unsigned char>(text[i]))) {
            ++seen;
            if (seen > cp) {  // start of codepoint index cp = offset after cp
                return i;
            }
        }
    }
    return text.size();
}

std::size_t codepointCount(std::string_view text) {
    std::size_t cp = 0;
    for (char c : text) {
        if (!isContinuation(static_cast<unsigned char>(c))) {
            ++cp;
        }
    }
    return cp;
}

std::vector<VisualLine> wrapLine(std::string_view line, std::size_t lineStart,
                                 LineStyle style, const ITextMeasurer& m,
                                 int wrapWidth) {
    std::vector<VisualLine> out;
    auto flush = [&](std::size_t segBegin, std::size_t segEnd) {
        out.push_back({lineStart + segBegin, segEnd - segBegin, 0});
    };

    if (wrapWidth <= 0 || line.empty() ||
        m.textWidth(line, style) <= wrapWidth) {
        flush(0, line.size());
    } else {
        std::size_t segBegin = 0;
        std::size_t i = 0;
        std::size_t cpsTo = 0;  // code points before segBegin
        while (i < line.size()) {
            while (i < line.size() && line[i] == ' ') {
                ++i;  // spaces before a word (leading spaces skipped)
            }
            std::size_t wordBegin = i;
            while (i < line.size() && line[i] != ' ') {
                ++i;
            }
            std::size_t wordEnd = i;
            if (wordBegin == line.size()) {
                break;  // only trailing spaces remain
            }
            const std::size_t testEnd =
                std::min(wordEnd, line.size());  // word incl. no trailing sp.
            if (m.textWidth(line.substr(segBegin, testEnd - segBegin),
                            style) <= wrapWidth) {
                continue;  // fits on current visual line
            }
            if (wordBegin > segBegin) {
                flush(segBegin, wordBegin);
                cpsTo += codepointCount(line.substr(segBegin, wordBegin - segBegin));
                segBegin = wordBegin;
                i = wordBegin;  // re-test this word on the fresh line
                continue;
            }
            // Single word wider than the wrap width: hard-split at the
            // largest fitting code-point prefix of the segment (at least
            // one code point). All offsets measured from segBegin.
            std::size_t splitByte = byteOffsetOfCodepoint(line, cpsTo + 1);
            for (std::size_t cand = cpsTo + 2;; ++cand) {
                std::size_t candByte = byteOffsetOfCodepoint(line, cand);
                if (candByte >= wordEnd ||
                    m.textWidth(line.substr(segBegin, candByte - segBegin),
                                style) > wrapWidth) {
                    break;
                }
                splitByte = candByte;
            }
            flush(segBegin, splitByte);
            cpsTo += codepointCount(line.substr(segBegin, splitByte - segBegin));
            segBegin = splitByte;
            i = splitByte;
        }
        flush(segBegin, line.size());
    }

    int y = 0;
    const int lh = m.lineHeight(style);
    for (VisualLine& v : out) {
        v.y = y;
        y += lh;
    }
    return out;
}

}  // namespace treemk::ui
