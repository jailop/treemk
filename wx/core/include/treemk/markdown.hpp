#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "treemk/regex.hpp"

namespace treemk::core {

// Ported from the reference pattern set (read once at S0/S1, docs/specs are
// the behavior authority). UTF-8 subjects; patterns compiled lazily once.
struct MarkdownPatterns {
    // links (docs/specs/links.md §1)
    static const Regex& wikiLink();      // [[t]] [[!t]] [[t|d]]
    static const Regex& markdownLink();  // [text](url) with optional ! image
    static const Regex& url();           // https?://\S+

    // lines (docs/specs/keys.md, tasks.md)
    static const Regex& listItem();   // ^(\s*)([-*+]|[0-9]+\.)\s+
    static const Regex& taskItem();   // ^(\s*)([-*+])\s+\[([ xX.]?)\]\s*
    static const Regex& heading();    // ^(#{1,6})\s+(.+)$
    static const Regex& codeFence();  // ^(\s*)(```|~~~)(.*)$
    static const Regex& blockquote();  // ^\s*>+ ?
    static const Regex& hrule();       // ^([-*_]\s*){3,}$

    // inline spans (S3 styling; exposed early so goldens exist)
    static const Regex& bold();          // **x** __x__ (lookbehind-free)
    static const Regex& italic();        // *x* or _x_ not part of **/__
    static const Regex& strikethrough(); // ~~x~~
    static const Regex& inlineCode();    // `x`
};

struct WikiLinkInfo {
    std::string target;
    std::string display;
    bool isInclusion = false;
    std::size_t start = 0;  // byte offsets into the subject
    std::size_t length = 0;
};

struct MarkdownLinkInfo {
    std::string text;
    std::string url;
    bool isImage = false;
    std::size_t start = 0;
    std::size_t length = 0;
};

std::vector<WikiLinkInfo> parseWikiLinks(std::string_view text);
std::vector<MarkdownLinkInfo> parseMarkdownLinks(std::string_view text);

inline bool isExternalUrl(std::string_view url) {
    return url.find("://") != std::string_view::npos ||
           url.rfind("mailto:", 0) == 0;
}

struct TaskItemInfo {
    bool valid = false;
    std::string indent;
    std::string marker;  // - * +
    std::string state;   // " ", "x", "X", "." (or empty for [])
    std::string content;
    std::size_t stateStart = 0;  // byte offset of the state char in the line
};

struct HeadingInfo {
    int level = 1;      // 1..6
    std::size_t line = 0;  // 0-based document line
    std::string title;  // heading text (trimmed)
    std::string slug;   // anchor slug (headingSlug of title)
};

// Extract headings for the outline panel (level, line, title, slug).
std::vector<HeadingInfo> extractOutline(std::string_view text);

enum class SpanKind : unsigned char {
    Strong = 1,
    Em = 2,
    Strike = 3,
    Code = 4,       // `inline code`
    LinkText = 5,   // display part of [t](u) or [[note]] -> color+underline
    Marker = 6,     // the syntax chars themselves (* _ ` ) etc. -> subtle color
};

struct StyledSpan {
    std::size_t start = 0;
    std::size_t length = 0;
    SpanKind kind = SpanKind::Strong;
};

// Inline styling spans for one line (line-local offsets). Spans may touch:
// content spans (Strong/Em/Strike/Code bodies, LinkText) exclude their own
// marker chars; Marker spans cover those excluded chars (also the "## " of
// a heading). Sorted by start.
std::vector<StyledSpan> styledSpans(std::string_view line);

struct LatexSpan {
    std::size_t start = 0;  // line-local, includes the $ delimiters
    std::size_t length = 0;
    std::string content;    // tex between the $s
    bool display = false;   // $$...$$ (single-line form)
};

// Inline $...$ and single-line $$...$$ spans (line-local offsets). Content
// must not be empty and must not start/end with whitespace (avoids price
// strings like "$ 5"). Used by the S5 prerender pipeline.
std::vector<LatexSpan> latexSpans(std::string_view line);

struct ListItemInfo {
    bool valid = false;
    bool ordered = false;
    std::string indent;
    std::string marker;  // "-" "*" "+" or "3."
    std::string content;
};

struct LinkAtPos {
    enum class Kind { None, Wiki, Markdown, Image, External } kind =
        Kind::None;
    std::string target;   // wiki target / link url
    std::string display;  // display text / alt
    std::size_t start = 0;
    std::size_t length = 0;
};

// All link spans on a line (wiki first, then markdown, then bare URLs),
// for painting underlines. Sorted by start; no dedup needed (spans from
// different kinds can overlap; the painter draws all).
std::vector<LinkAtPos> linkSpans(std::string_view line);

// Link containing byte offset `pos` within `line` (offsets are line-local).
// Wiki spans win over markdown spans; [[...]] inclusion flagged via target.
LinkAtPos linkAt(std::string_view line, std::size_t pos);

bool isTaskItem(std::string_view line);
TaskItemInfo parseTaskItem(std::string_view line);
bool isListItem(std::string_view line);
ListItemInfo parseListItem(std::string_view line);
bool isHeading(std::string_view line);
bool isHrule(std::string_view line);
bool isEmptyBullet(std::string_view line);  // "- " with nothing after

// Leading indent in columns: ' ' = 1, '\t' = 4 (keys.md §3, tasks.md §4).
int indentColumns(std::string_view line);

// Word/char counts for the status bar (keys.md §10 / S7.5). Words = maximal
// runs of non-whitespace, excluding pure-punctuation runs.
struct DocCounts {
    int words = 0;
    int chars = 0;   // UTF-8 code points
    int lines = 0;
};
DocCounts countDocument(std::string_view text);

}  // namespace treemk::core
