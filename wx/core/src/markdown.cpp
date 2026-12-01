#include "treemk/markdown.hpp"

#include "treemk/slug.hpp"

#include <algorithm>
#include <cctype>
#include <string>

namespace treemk::core {
namespace {

// UTF-8 aware trim of ASCII whitespace only (specs trim surrounding spaces).
std::string trim(std::string_view s) {
    auto isws = [](unsigned char c) {
        return c == ' ' || c == '\t' || c == '\n' || c == '\r';
    };
    std::size_t b = 0, e = s.size();
    while (b < e && isws(static_cast<unsigned char>(s[b]))) ++b;
    while (e > b && isws(static_cast<unsigned char>(s[e - 1]))) --e;
    return std::string(s.substr(b, e - b));
}

bool orderedMarker(std::string_view marker) {
    if (marker.empty() || marker.back() != '.') {
        return false;
    }
    for (char c : marker.substr(0, marker.size() - 1)) {
        if (!std::isdigit(static_cast<unsigned char>(c))) {
            return false;
        }
    }
    return marker.size() > 1;
}

}  // namespace

const Regex& MarkdownPatterns::wikiLink() {
    static const Regex r("\\[\\[(!)?([^|\\]]+)(\\|([^\\]]+))?\\]\\]");
    return r;
}
const Regex& MarkdownPatterns::markdownLink() {
    static const Regex r("(!)?\\[([^\\]]+)\\]\\(([^\\)]+)\\)");
    return r;
}
const Regex& MarkdownPatterns::url() {
    static const Regex r("https?://[^\\s]+");
    return r;
}
const Regex& MarkdownPatterns::listItem() {
    static const Regex r(R"(^(\s*)([-*+]|[0-9]+\.)\s+)");
    return r;
}
const Regex& MarkdownPatterns::taskItem() {
    static const Regex r(R"(^(\s*)([-*+])\s+\[([ xX.]?)\])");
    return r;
}
const Regex& MarkdownPatterns::heading() {
    static const Regex r(R"(^(#{1,6})\s+(.+)$)");
    return r;
}
namespace {
bool codeFenceMatch(std::string_view line) {
    return MarkdownPatterns::codeFence().matches(line);
}
std::string coreSlug(std::string_view title) {
    return headingSlug(std::string(title));
}
}  // namespace

const Regex& MarkdownPatterns::codeFence() {
    static const Regex r(R"(^(\s*)(```|~~~)(.*)$)");
    return r;
}
const Regex& MarkdownPatterns::blockquote() {
    static const Regex r(R"(^\s*>+ ?)");
    return r;
}
const Regex& MarkdownPatterns::hrule() {
    static const Regex r(R"(^([-*_][ \t]*){3,}$)");
    return r;
}
const Regex& MarkdownPatterns::bold() {
    static const Regex r(R"((\*\*|__)(?=\S)(.+?)(?<=\S)\1)");
    return r;
}
const Regex& MarkdownPatterns::italic() {
    static const Regex r(
        R"((?<![\*_])\*(?=\S)([^*]+?)(?<=\S)\*(?!\*)|(?<!_)_(?=\S)([^_]+?)(?<=\S)_(?![_\*]))");
    return r;
}
const Regex& MarkdownPatterns::strikethrough() {
    static const Regex r(R"(~~(?=\S)(.+?)(?<=\S)~~)");
    return r;
}
const Regex& MarkdownPatterns::inlineCode() {
    static const Regex r(R"(`[^`\n]+`)");
    return r;
}

std::vector<WikiLinkInfo> parseWikiLinks(std::string_view text) {
    std::vector<WikiLinkInfo> out;
    for (const Match& m : MarkdownPatterns::wikiLink().findAll(text)) {
        WikiLinkInfo info;
        info.isInclusion = !m.group(1).empty();
        info.target = trim(m.group(2));
        info.display = trim(m.group(4));
        if (info.display.empty()) {
            info.display = info.target;
        }
        info.start = m.start();
        info.length = m.end() - m.start();
        out.push_back(std::move(info));
    }
    return out;
}

std::vector<MarkdownLinkInfo> parseMarkdownLinks(std::string_view text) {
    std::vector<MarkdownLinkInfo> out;
    for (const Match& m : MarkdownPatterns::markdownLink().findAll(text)) {
        MarkdownLinkInfo info;
        info.isImage = !m.group(1).empty();
        info.text = trim(m.group(2));
        info.url = trim(m.group(3));
        info.start = m.start();
        info.length = m.end() - m.start();
        out.push_back(std::move(info));
    }
    return out;
}

std::vector<LinkAtPos> linkSpans(std::string_view line) {
    std::vector<LinkAtPos> out;
    for (const auto& w : parseWikiLinks(line)) {
        LinkAtPos p;
        p.kind = LinkAtPos::Kind::Wiki;
        p.target = (w.isInclusion ? "!" : "") + w.target;
        p.display = w.display;
        p.start = w.start;
        p.length = w.length;
        out.push_back(std::move(p));
    }
    for (const auto& ml : parseMarkdownLinks(line)) {
        LinkAtPos p;
        p.kind = ml.isImage            ? LinkAtPos::Kind::Image
                 : isExternalUrl(ml.url) ? LinkAtPos::Kind::External
                                         : LinkAtPos::Kind::Markdown;
        p.target = ml.url;
        p.display = ml.text;
        p.start = ml.start;
        p.length = ml.length;
        out.push_back(std::move(p));
    }
    for (const Match& u : MarkdownPatterns::url().findAll(line)) {
        bool inside = false;
        for (const LinkAtPos& p : out) {
            if (u.start() >= p.start && u.end() <= p.start + p.length) {
                inside = true;
                break;
            }
        }
        if (!inside) {
            LinkAtPos p;
            p.kind = LinkAtPos::Kind::External;
            p.target = std::string(u.text());
            p.display = p.target;
            p.start = u.start();
            p.length = u.end() - u.start();
            out.push_back(std::move(p));
        }
    }
    std::sort(out.begin(), out.end(),
              [](const LinkAtPos& a, const LinkAtPos& b) {
                  return a.start < b.start;
              });
    return out;
}

LinkAtPos linkAt(std::string_view line, std::size_t pos) {
    for (const auto& w : parseWikiLinks(line)) {
        if (pos >= w.start && pos <= w.start + w.length) {
            LinkAtPos out;
            out.kind = LinkAtPos::Kind::Wiki;
            out.target = (w.isInclusion ? "!" : "") + w.target;
            out.display = w.display;
            out.start = w.start;
            out.length = w.length;
            return out;
        }
    }
    for (const auto& ml : parseMarkdownLinks(line)) {
        if (pos >= ml.start && pos <= ml.start + ml.length) {
            LinkAtPos out;
            out.kind = ml.isImage        ? LinkAtPos::Kind::Image
                       : isExternalUrl(ml.url) ? LinkAtPos::Kind::External
                                               : LinkAtPos::Kind::Markdown;
            out.target = ml.url;
            out.display = ml.text;
            out.start = ml.start;
            out.length = ml.length;
            return out;
        }
    }
    for (const Match& u : MarkdownPatterns::url().findAll(line)) {
        if (pos >= u.start() && pos <= u.end()) {
            LinkAtPos out;
            out.kind = LinkAtPos::Kind::External;
            out.target = std::string(u.text());
            out.display = out.target;
            out.start = u.start();
            out.length = u.end() - u.start();
            return out;
        }
    }
    return {};
}

bool isTaskItem(std::string_view line) {
    return MarkdownPatterns::taskItem().matches(line);
}

TaskItemInfo parseTaskItem(std::string_view line) {
    TaskItemInfo info;
    Match m = MarkdownPatterns::taskItem().match(line);
    if (m.empty()) {
        return info;
    }
    info.valid = true;
    info.indent = std::string(m.group(1));
    info.marker = std::string(m.group(2));
    info.state = std::string(m.group(3));
    if (m.end() < line.size()) {
        info.content = trim(line.substr(m.end()));
    }
    info.stateStart = m.groupStart(3);
    return info;
}

bool isListItem(std::string_view line) {
    return MarkdownPatterns::listItem().matches(line);
}

ListItemInfo parseListItem(std::string_view line) {
    ListItemInfo info;
    Match m = MarkdownPatterns::listItem().match(line);
    if (m.empty()) {
        return info;
    }
    info.valid = true;
    info.indent = std::string(m.group(1));
    info.marker = std::string(m.group(2));
    info.ordered = orderedMarker(info.marker);
    if (m.end() < line.size()) {
        info.content = trim(line.substr(m.end()));
    }
    return info;
}

bool isHeading(std::string_view line) {
    return MarkdownPatterns::heading().matches(line);
}
bool isHrule(std::string_view line) {
    return MarkdownPatterns::hrule().matches(line);
}
bool isEmptyBullet(std::string_view line) {
    ListItemInfo info = parseListItem(line);
    return info.valid && info.content.empty();
}

namespace {
void pushSpan(std::vector<StyledSpan>& out, std::size_t start,
              std::size_t end, SpanKind kind) {
    // groupEnd() can be (std::size_t)-1 for unmatched groups; end>start
    // additionally rejects that sentinel.
    if (end != static_cast<std::size_t>(-1) && end > start) {
        out.push_back({start, end - start, kind});
    }
}
}  // namespace

std::vector<StyledSpan> styledSpans(std::string_view line) {
    std::vector<StyledSpan> out;
    // fenced/code-line handling is the caller's business (whole-line style).
    for (const Match& m : MarkdownPatterns::bold().findAll(line)) {
        pushSpan(out, m.groupStart(2), m.groupEnd(2), SpanKind::Strong);
        pushSpan(out, m.start(), m.groupStart(2), SpanKind::Marker);
        pushSpan(out, m.groupEnd(2), m.end(), SpanKind::Marker);
    }
    for (const Match& m : MarkdownPatterns::italic().findAll(line)) {
        // group 1 = *star* content, group 2 = _under_ content (one empty)
        const std::size_t gs = m.hasGroup(1) && !m.group(1).empty()
                                   ? m.groupStart(1)
                                   : m.groupStart(2);
        const std::size_t ge = m.hasGroup(1) && !m.group(1).empty()
                                   ? m.groupEnd(1)
                                   : m.groupEnd(2);
        pushSpan(out, gs, ge, SpanKind::Em);
        pushSpan(out, m.start(), gs, SpanKind::Marker);
        pushSpan(out, ge, m.end(), SpanKind::Marker);
    }
    for (const Match& m : MarkdownPatterns::strikethrough().findAll(line)) {
        pushSpan(out, m.groupStart(1), m.groupEnd(1), SpanKind::Strike);
        pushSpan(out, m.start(), m.groupStart(1), SpanKind::Marker);
        pushSpan(out, m.groupEnd(1), m.end(), SpanKind::Marker);
    }
    for (const Match& m : MarkdownPatterns::inlineCode().findAll(line)) {
        pushSpan(out, m.start() + 1, m.end() - 1, SpanKind::Code);
        pushSpan(out, m.start(), m.start() + 1, SpanKind::Marker);
        pushSpan(out, m.end() - 1, m.end(), SpanKind::Marker);
    }
    // heading prefix "## " is a marker; title stays text color
    {
        Match m = MarkdownPatterns::heading().match(line);
        if (!m.empty()) {
            pushSpan(out, m.start(), m.groupStart(2), SpanKind::Marker);
        }
    }
    // links: color the whole [..](..) display text; markers subtle
    for (const Match& m : MarkdownPatterns::markdownLink().findAll(line)) {
        pushSpan(out, m.groupStart(2), m.groupEnd(2), SpanKind::LinkText);
        pushSpan(out, m.start(), m.groupStart(2), SpanKind::Marker);
        pushSpan(out, m.groupEnd(2), m.end(), SpanKind::Marker);
    }
    std::sort(out.begin(), out.end(), [](const StyledSpan& a,
                                         const StyledSpan& b) {
        return a.start < b.start;
    });
    return out;
}

std::vector<LatexSpan> latexSpans(std::string_view line) {
    std::vector<LatexSpan> out;
    std::size_t i = 0;
    while (i < line.size()) {
        if (line[i] != '$') {
            ++i;
            continue;
        }
        if (i > 0 && line[i - 1] == '\\') {
            ++i;  // escaped \$
            continue;
        }
        const bool display = i + 1 < line.size() && line[i + 1] == '$';
        const std::size_t openLen = display ? 2 : 1;
        const std::size_t close = line.find("$$", i + openLen);
        const std::size_t closeSingle = line.find('$', i + openLen);
        std::size_t end = std::string_view::npos;
        std::size_t closeLen = 0;
        if (display) {
            if (close != std::string_view::npos) {
                end = close;
                closeLen = 2;
            }
        } else if (closeSingle != std::string_view::npos &&
                   (close == std::string_view::npos ||
                    closeSingle < close)) {
            end = closeSingle;
            closeLen = 1;
        } else if (display) {
            // unterminated $$ on line: skip both $
            i += 2;
            continue;
        } else {
            ++i;
            continue;
        }
        if (end != std::string_view::npos && end > i + openLen) {
            std::string_view content = line.substr(i + openLen,
                                                   end - (i + openLen));
            if (!content.empty() && content.front() != ' ' &&
                content.back() != ' ') {
                LatexSpan sp;
                sp.start = i;
                sp.length = end + closeLen - i;
                sp.content = std::string(content);
                sp.display = display;
                out.push_back(std::move(sp));
                i = end + closeLen;
                continue;
            }
        }
        i += openLen;
    }
    return out;
}

std::vector<HeadingInfo> extractOutline(std::string_view text) {
    std::vector<HeadingInfo> out;
    // Fenced code blocks can contain "# comment" lines; skip inside fences.
    bool inFence = false;
    std::size_t lineNo = 0;
    std::size_t pos = 0;
    while (pos <= text.size()) {
        std::size_t nl = text.find('\n', pos);
        std::string_view line =
            text.substr(pos, nl == std::string_view::npos
                                ? std::string_view::npos
                                : nl - pos);
        if (codeFenceMatch(line)) {
            inFence = !inFence;
        } else if (!inFence) {
            Match m = MarkdownPatterns::heading().match(line);
            if (!m.empty()) {
                HeadingInfo h;
                h.level = static_cast<int>(m.group(1).size());
                h.line = lineNo;
                h.title = trim(m.group(2));
                h.slug = coreSlug(h.title);
                out.push_back(std::move(h));
            }
        }
        ++lineNo;
        if (nl == std::string_view::npos) {
            break;
        }
        pos = nl + 1;
    }
    return out;
}

int indentColumns(std::string_view line) {
    int cols = 0;
    for (char c : line) {
        if (c == ' ') {
            ++cols;
        } else if (c == '\t') {
            cols += 4;
        } else {
            break;
        }
    }
    return cols;
}

DocCounts countDocument(std::string_view text) {
    DocCounts c;
    bool inWord = false;
    bool wordHasAlnum = false;
    auto flush = [&]() {
        if (inWord && wordHasAlnum) {
            ++c.words;
        }
        inWord = false;
        wordHasAlnum = false;
    };
    for (std::size_t i = 0; i < text.size(); ++i) {
        unsigned char ch = static_cast<unsigned char>(text[i]);
        if (ch == '\n') {
            flush();
            ++c.lines;
            ++c.chars;
            continue;
        }
        if (ch < 0x80) {
            if (std::isspace(ch)) {
                flush();
            } else {
                if (!inWord) {
                    inWord = true;
                }
                if (std::isalnum(ch)) {
                    wordHasAlnum = true;
                }
            }
            ++c.chars;
        } else {
            // UTF-8 lead byte counts as a code point; continuation bytes
            // belong to the current char/word.
            if ((ch & 0xC0) != 0x80) {
                if (!inWord) {
                    inWord = true;
                }
                wordHasAlnum = true;  // letters assumed in non-ASCII ranges
                ++c.chars;
            }
        }
    }
    flush();
    if (!text.empty() && text.back() != '\n') {
        ++c.lines;  // trailing line without newline still counts
    }
    return c;
}

}  // namespace treemk::core
