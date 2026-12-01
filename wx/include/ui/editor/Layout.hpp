#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

namespace treemk::ui {

// Style categories affecting metrics in layout v1 (single-run lines).
enum class LineStyle : std::uint8_t {
    Text = 0,
    Heading1,
    Heading2,
    Heading3,
    Heading4,
    Heading5,
    Heading6,
    Code,      // inside fenced block
    FencedMeta  // the ``` line itself
};

inline bool isHeadingStyle(LineStyle s) {
    return s >= LineStyle::Heading1 && s <= LineStyle::Heading6;
}

// Measures text and reports line metrics. The layout engine depends only on
// this interface, so wrapping is testable headless with a mock; MarkdownView
// supplies the wx implementation (plan D4).
class ITextMeasurer {
public:
    virtual ~ITextMeasurer() = default;

    // Advance width of a whole run in pixels.
    virtual int textWidth(std::string_view text, LineStyle style) const = 0;
    // Advance width of the first `codepoints` UTF-8 code points.
    virtual int prefixWidth(std::string_view text, std::size_t codepoints,
                            LineStyle style) const = 0;
    virtual int lineHeight(LineStyle style) const = 0;
    // x offset of code point index `codepoints` within `text`.
    int xOfCodepoint(std::string_view text, std::size_t codepoints,
                     LineStyle style) const {
        return codepoints == 0 ? 0 : prefixWidth(text, codepoints, style);
    }
};

struct VisualLine {
    std::size_t start = 0;   // byte offset of the first char shown
    std::size_t length = 0;  // bytes until end of this visual line (no \n)
    int y = 0;               // top pixel of this visual line
};

// Breaks one document line into visual lines of at most `wrapWidth` px.
// Breaks at spaces (word wrap); overlong words are hard-split at code point
// boundaries. Tabs are NOT expanded by the measurer seam — callers pass the
// measured text as-is (layout v1 renders tabs as a fixed gap via the
// measurer's own handling).
std::vector<VisualLine> wrapLine(std::string_view line, std::size_t lineStart,
                                 LineStyle style, const ITextMeasurer& m,
                                 int wrapWidth);

// Code-point (not byte) index of the code point containing byte offset
// `pos` within [begin, end).
std::size_t codepointIndexOf(std::string_view text, std::size_t byteOffset);
// Byte offset of code point index `cp` in `text` (clamped to text size).
std::size_t byteOffsetOfCodepoint(std::string_view text, std::size_t cp);
std::size_t codepointCount(std::string_view text);

}  // namespace treemk::ui
