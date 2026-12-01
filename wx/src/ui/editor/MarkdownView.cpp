#include "ui/editor/MarkdownView.hpp"

#include <wx/clipbrd.h>
#include <wx/dcmemory.h>
#include <wx/dcbuffer.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>

#include "treemk/fileutils.hpp"
#include "treemk/markdown.hpp"
#include "treemk/regex.hpp"
#include "treemk/slug.hpp"

namespace treemk::ui {
namespace {

constexpr int kMarginX = 10;
constexpr int kScrollBarWidth = 15;

bool utf8Cont(unsigned char c) {
    return (c & 0xC0) == 0x80;
}

std::string toUtf8(const wxString& s) {
    wxScopedCharBuffer b = s.ToUTF8();
    return std::string(b.data(), b.length());
}

}  // namespace

// wx memory DC that also measures all editor styles (ITextMeasurer impl).
class WxMeasurer final : public ITextMeasurer {
public:
    explicit WxMeasurer(const ThemeTokens& theme) : m_theme(theme) {
        m_bitmap = wxBitmap(1, 1);
        m_dc = new wxMemoryDC(m_bitmap);
        const int base = theme.bodyFont.GetPointSize();
        m_fonts[(int)LineStyle::Text] = theme.bodyFont;
        for (int level = 1; level <= 6; ++level) {
            wxFont f = theme.bodyFont;
            f.SetPointSize(std::max(6, base + (7 - level) * 2));
            f.SetWeight(wxFONTWEIGHT_BOLD);
            m_fonts[(int)LineStyle::Heading1 + level - 1] = f;
        }
        m_fonts[(int)LineStyle::Code] = theme.monoFont;
        m_fonts[(int)LineStyle::FencedMeta] = theme.monoFont;
        for (int i = 0; i < kStyleCount; ++i) {
            m_dc->SetFont(m_fonts[i]);
            m_heights[i] = m_dc->GetTextExtent(wxString("Ag|")).GetHeight() + 4;
        }
    }

    ~WxMeasurer() override {
        m_dc->SelectObject(wxNullBitmap);
        delete m_dc;
    }

    int textWidth(std::string_view text, LineStyle style) const override {
        m_dc->SetFont(m_fonts[(int)style]);
        return m_dc->GetTextExtent(
                   wxString::FromUTF8(text.data(), text.size()))
            .GetWidth();
    }

    int prefixWidth(std::string_view text, std::size_t codepoints,
                    LineStyle style) const override {
        return textWidth(text.substr(0, byteOffsetOfCodepoint(text, codepoints)),
                         style);
    }

    int lineHeight(LineStyle style) const override {
        return m_heights[(int)style];
    }

    const wxFont& font(LineStyle style) const { return m_fonts[(int)style]; }

private:
    static constexpr int kStyleCount = (int)LineStyle::FencedMeta + 1;
    ThemeTokens m_theme;
    wxBitmap m_bitmap;
    wxMemoryDC* m_dc = nullptr;
    wxFont m_fonts[kStyleCount];
    int m_heights[kStyleCount];
};

wxDEFINE_EVENT(TREEMK_EVT_EDIT, wxCommandEvent);
wxDEFINE_EVENT(TREEMK_EVT_LINK, wxCommandEvent);

MarkdownView::MarkdownView(wxWindow* parent, const ThemeTokens& theme)
    : wxControl(parent, wxID_ANY, wxDefaultPosition, {400, 300},
                wxWANTS_CHARS),
      m_theme(theme) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetBackgroundColour(theme.background);
    m_scrollBar = new wxScrollBar(this, wxID_ANY, wxDefaultPosition,
                                  wxDefaultSize, wxSB_VERTICAL);

    Bind(wxEVT_PAINT, &MarkdownView::onPaint, this);
    Bind(wxEVT_SIZE, &MarkdownView::onSize, this);
    Bind(wxEVT_KEY_DOWN, &MarkdownView::onKeyDown, this);
    Bind(wxEVT_CHAR, &MarkdownView::onChar, this);
    Bind(wxEVT_LEFT_DOWN, &MarkdownView::onMouseDown, this);
    Bind(wxEVT_MOTION, &MarkdownView::onMouseMotion, this);
    Bind(wxEVT_LEFT_UP, &MarkdownView::onMouseUp, this);
    Bind(wxEVT_MOUSEWHEEL, &MarkdownView::onWheel, this);
    Bind(wxEVT_SCROLL_TOP, &MarkdownView::onScroll, this);
    Bind(wxEVT_SCROLL_BOTTOM, &MarkdownView::onScroll, this);
    Bind(wxEVT_SCROLL_THUMBTRACK, &MarkdownView::onScroll, this);
    Bind(wxEVT_SCROLL_CHANGED, &MarkdownView::onScroll, this);
    Bind(wxEVT_SET_FOCUS, &MarkdownView::onSetFocus, this);
    Bind(wxEVT_KILL_FOCUS, &MarkdownView::onKillFocus, this);
    m_caretTimer.SetOwner(this);
    Bind(wxEVT_TIMER, &MarkdownView::onCaretTimer, this);

    m_buffer.setText("");
    relayout();
}

MarkdownView::~MarkdownView() = default;

// ---------- model/layout plumbing ----------

void MarkdownView::loadText(std::string_view text, bool hadBom) {
    m_buffer.setText(text);
    m_hadBom = hadBom;
    m_caret = 0;
    m_selAnchor = kNoSel;
    m_scrollY = 0;
    m_modified = false;
    m_matches.clear();
    m_modified = false;
    m_savedRevision = m_buffer.revision();
    relayout();
    syncScrollBar();
    Refresh();
}

bool MarkdownView::saveFile(const wxString& path) {
    std::string_view content = m_buffer.text();
    bool crlf = content.size() > 3 && content.find('\r') != std::string::npos;
    auto r = core::writeTextFile(path.ToStdString(), content, m_hadBom, crlf);
    if (!r.success) {
        return false;
    }
    m_path = path;
    markSaved();
    return true;
}

void MarkdownView::setFonts(const wxFont& body, const wxFont& mono) {
    m_theme.bodyFont = body;
    m_theme.monoFont = mono;
    m_measurer.reset();
    m_lineHashes.clear();
    relayout();
    Refresh();
}

void MarkdownView::setTheme(const ThemeTokens& theme) {
    m_theme = theme;
    SetBackgroundColour(theme.background);
    m_measurer.reset();  // fonts/line heights may differ per theme
    m_lineHashes.clear();
    relayout();
    Refresh();
}

namespace {
std::uint64_t fnv1a(std::string_view text) {
    std::uint64_t h = 1469598103934665603ULL;
    for (unsigned char c : text) {
        h = (h ^ c) * 1099511628211ULL;
    }
    return h;
}
}  // namespace

void MarkdownView::recomputeFenceState() {
    m_fenced.assign(std::max<std::size_t>(1, m_buffer.lineCount()), 0);
    bool inside = false;
    for (std::size_t i = 0; i < m_buffer.lineCount(); ++i) {
        std::string_view text = m_buffer.lineText(i);
        // Cheap pre-filter before the regex (find is SIMD-ish, regex is not).
        if ((text.find("```") != std::string_view::npos ||
             text.find("~~~") != std::string_view::npos) &&
            core::MarkdownPatterns::codeFence().matches(text)) {
            m_fenced[i] = 2;
            inside = !inside;
        } else if (inside) {
            m_fenced[i] = 1;
        }
    }
}

LineStyle MarkdownView::styleForLine(std::size_t line) const {
    if (line < m_fenced.size()) {
        if (m_fenced[line] == 1) {
            return LineStyle::Code;
        }
        if (m_fenced[line] == 2) {
            return LineStyle::FencedMeta;
        }
    }
    core::Match m =
        core::MarkdownPatterns::heading().match(m_buffer.lineText(line));
    if (!m.empty()) {
        const std::size_t level =
            std::min<std::size_t>(m.group(1).size(), 6);
        return static_cast<LineStyle>(static_cast<int>(LineStyle::Heading1) +
                                      level - 1);
    }
    return LineStyle::Text;
}

bool MarkdownView::wrapNeedsFull(const std::vector<std::uint64_t>& oldHashes,
                                 const std::vector<std::uint64_t>& newHashes,
                                 std::vector<std::size_t>& changed) const {
    if (oldHashes.size() != newHashes.size()) {
        return true;  // lines added/removed: alignment shifted
    }
    for (std::size_t i = 0; i < oldHashes.size(); ++i) {
        if (oldHashes[i] != newHashes[i]) {
            changed.push_back(i);
        }
    }
    if (changed.empty()) {
        return false;  // nothing to do (e.g. caret-only change)
    }
    if (changed.size() > 8) {
        return true;  // big multi-line edit; keep it simple
    }
    // A changed line containing fence syntax alters styles of later lines:
    // those lines' content didn't change but their layout (style) did.
    for (std::size_t i : changed) {
        const std::string_view text = m_buffer.lineText(i);
        if ((text.find("```") != std::string_view::npos ||
             text.find("~~~") != std::string_view::npos ||
             text.find('#') != std::string_view::npos) ) {
            return true;
        }
    }
    return false;
}

void MarkdownView::relayout() {
    if (!m_measurer) {
        m_measurer = std::make_unique<WxMeasurer>(m_theme);
    }
    const wxSize client = GetClientSize();
    const int wrapWidth = std::max(
        80, client.x - 2 * kMarginX - kScrollBarWidth);
    const std::size_t lines = m_buffer.lineCount();

    std::vector<std::uint64_t> newHashes(lines);
    for (std::size_t i = 0; i < lines; ++i) {
        newHashes[i] = fnv1a(m_buffer.lineText(i));
    }

    std::vector<std::size_t> changed;
    const bool full = wrapNeedsFull(m_lineHashes, newHashes, changed);

    if (!full) {
        if (changed.empty()) {
            m_lineHashes = std::move(newHashes);
            return;
        }
        // Cheap fence state check only cares if any changed line is a fence;
        // wrapNeedsFull already forced full relayout for fence chars, so the
        // existing m_fenced remains valid for the untouched lines, but line
        // hashes moved with content (same index), so styles are stable.
        for (std::size_t i : changed) {
            const LineStyle style = styleForLine(i);
            LineMetrics lm;
            lm.visual = wrapLine(m_buffer.lineText(i), m_buffer.lineStart(i),
                                 style, *m_measurer, wrapWidth);
            lm.height =
                m_measurer->lineHeight(style) *
                static_cast<int>(lm.visual.size());
            if (style == LineStyle::Text || isHeadingStyle(style)) {
                lm.spans = core::styledSpans(m_buffer.lineText(i));
            }
            if (i < m_lines.size()) {
                m_lines[i] = std::move(lm);
            } else {
                m_lines.push_back(std::move(lm));
            }
            if (i < m_lineStyles.size()) {
                m_lineStyles[i] = static_cast<unsigned char>(style);
            } else {
                m_lineStyles.push_back(static_cast<unsigned char>(style));
            }
        }
        m_lineHashes = std::move(newHashes);
        return;
    }

    recomputeFenceState();
    m_lines.assign(lines, {});
    m_lineStyles.assign(lines, 0);
    for (std::size_t i = 0; i < lines; ++i) {
        const LineStyle style = styleForLine(i);
        LineMetrics lm;
        lm.visual = wrapLine(m_buffer.lineText(i), m_buffer.lineStart(i),
                             style, *m_measurer, wrapWidth);
        lm.height =
            m_measurer->lineHeight(style) * static_cast<int>(lm.visual.size());
        if (style == LineStyle::Text || isHeadingStyle(style)) {
            lm.spans = core::styledSpans(m_buffer.lineText(i));
        }
        m_lines[i] = std::move(lm);
        m_lineStyles[i] = static_cast<unsigned char>(style);
    }
    m_lineHashes = std::move(newHashes);
}

int MarkdownView::viewportHeight() const {
    return std::max(1, GetClientSize().y);
}

int MarkdownView::totalHeight() const {
    int h = 4;
    for (const LineMetrics& lm : m_lines) {
        h += lm.height;
    }
    return h;
}

void MarkdownView::clampScroll() {
    m_scrollY = std::clamp(m_scrollY, 0,
                           std::max(0, totalHeight() - viewportHeight()));
}

void MarkdownView::syncScrollBar() {
    m_scrollBar->SetScrollbar(m_scrollY, viewportHeight(), totalHeight(),
                         std::max(1, viewportHeight()), true);
}

int MarkdownView::lineYOffset(std::size_t line) const {
    int y = 2;
    for (std::size_t i = 0; i < line && i < m_lines.size(); ++i) {
        y += m_lines[i].height;
    }
    return y;
}

void MarkdownView::ensureCaretVisible() {
    clampScroll();
    syncScrollBar();
}

std::size_t MarkdownView::posFromXY(wxPoint pt) const {
    const int y = pt.y + m_scrollY - 2;
    int acc = 0;
    for (std::size_t i = 0; i < m_lines.size(); ++i) {
        const LineMetrics& lm = m_lines[i];
        if (y < acc + lm.height || i + 1 == m_lines.size()) {
            const LineStyle style = styleForLine(i);
            const int lh = m_measurer->lineHeight(style);
            std::size_t v = lm.visual.empty()
                               ? 0
                               : std::min<std::size_t>(
                                     std::max(0, y - acc) / std::max(1, lh),
                                     lm.visual.size() - 1);
            const VisualLine& vl = lm.visual[v];
            std::string_view seg =
                std::string_view(m_buffer.text())
                    .substr(vl.start, vl.length);
            const std::size_t cps = codepointCount(seg);
            std::size_t lo = 0, hi = cps;
            const int x = pt.x - kMarginX;
            while (lo < hi) {
                const std::size_t mid = (lo + hi + 1) / 2;
                if (m_measurer->xOfCodepoint(seg, mid, style) <= x) {
                    lo = mid;
                } else {
                    hi = mid - 1;
                }
            }
            return std::min(vl.start + byteOffsetOfCodepoint(seg, lo),
                            m_buffer.lineEnd(i));
        }
        acc += lm.height;
    }
    return m_buffer.size();
}

wxPoint MarkdownView::caretPixel() const {
    const std::size_t line = m_buffer.lineOfPos(std::min(m_caret, m_buffer.size()));
    int y = lineYOffset(line) - m_scrollY;
    int x = kMarginX;
    if (line < m_lines.size()) {
        const LineStyle style = styleForLine(line);
        for (const VisualLine& vl : m_lines[line].visual) {
            if (m_caret <= vl.start + vl.length) {
                std::string_view seg =
                    std::string_view(m_buffer.text()).substr(vl.start,
                                                             vl.length);
                x += m_measurer->xOfCodepoint(
                    seg, codepointIndexOf(seg, m_caret - vl.start), style);
                y += vl.y;
                break;
            }
        }
    }
    return {x, y};
}

// ---------- selection/caret ----------

bool MarkdownView::hasSelection() const {
    return m_selAnchor != kNoSel && m_selAnchor != m_caret;
}

std::pair<std::size_t, std::size_t> MarkdownView::selectionRange() const {
    if (!hasSelection()) {
        return {m_caret, m_caret};
    }
    return {std::min(m_selAnchor, m_caret), std::max(m_selAnchor, m_caret)};
}

void MarkdownView::setCaret(std::size_t pos, bool extend) {
    m_caret = std::min(pos, m_buffer.size());
    if (!extend) {
        m_selAnchor = kNoSel;
    } else if (m_selAnchor == kNoSel) {
        m_selAnchor = m_caret;
    }
    m_buffer.resetTyping();
    ensureCaretVisible();
    Refresh();
}

bool MarkdownView::isWordChar(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
}

std::size_t MarkdownView::wordStart(std::size_t pos) const {
    while (pos > 0) {
        std::size_t back = pos - 1;
        while (back > 0 && utf8Cont(static_cast<unsigned char>(
                               m_buffer.charAt(back)))) {
            --back;
        }
        if (!isWordChar(m_buffer.charAt(back))) {
            if (pos == back) {  // whitespace char: consume it too
                pos = back;
                continue;
            }
            break;
        }
        pos = back;
        if (m_buffer.charAt(pos) == '\n') {
            break;
        }
    }
    return pos;
}

std::size_t MarkdownView::wordEnd(std::size_t pos) const {
    const std::size_t size = m_buffer.size();
    while (pos < size) {
        char c = m_buffer.charAt(pos);
        if (c == '\n') {
            break;
        }
        std::size_t next = pos + 1;
        while (next < size &&
               utf8Cont(static_cast<unsigned char>(m_buffer.charAt(next)))) {
            ++next;
        }
        if (!isWordChar(c)) {
            if (next == pos + 1 && std::isspace(static_cast<unsigned char>(c))) {
                pos = next;
                continue;
            }
            break;
        }
        pos = next;
    }
    return pos;
}

void MarkdownView::selectWordAt(std::size_t pos) {
    m_selAnchor = wordStart(pos);
    m_caret = wordEnd(pos);
    if (m_selAnchor == m_caret) {
        m_selAnchor = kNoSel;
    }
}

void MarkdownView::moveVertical(bool down, bool extend) {
    const std::size_t line = m_buffer.lineOfPos(m_caret);
    const int x = caretPixel().x;
    int y = lineYOffset(line) - m_scrollY;
    if (line < m_lines.size()) {
        const LineStyle style = styleForLine(line);
        for (const VisualLine& vl : m_lines[line].visual) {
            if (m_caret <= vl.start + vl.length) {
                y += vl.y + (down ? m_measurer->lineHeight(style) : 0) -
                     (down ? 0 : m_measurer->lineHeight(style));
                break;
            }
        }
    }
    const int probe = down ? y + m_measurer->lineHeight(styleForLine(line)) + 4
                           : y - 4;
    int acc = 2 - m_scrollY;
    for (std::size_t i = 0; i < m_lines.size(); ++i) {
        const LineMetrics& lm = m_lines[i];
        if (probe >= acc && probe < acc + lm.height) {
            const int local = probe - acc;
            const LineStyle style = styleForLine(i);
            const int lh = m_measurer->lineHeight(style);
            std::size_t v = lm.visual.empty()
                               ? 0
                               : std::min<std::size_t>(local / std::max(1, lh),
                                                       lm.visual.size() - 1);
            const VisualLine& vl = lm.visual[v];
            std::string_view seg =
                std::string_view(m_buffer.text()).substr(vl.start, vl.length);
            const int target = x - kMarginX;
            std::size_t cp = 0;
            while (cp + 1 <= codepointCount(seg) &&
                   m_measurer->xOfCodepoint(seg, cp + 1, style) <= target) {
                ++cp;
            }
            setCaret(vl.start + byteOffsetOfCodepoint(seg, cp), extend);
            return;
        }
        acc += lm.height;
    }
    setCaret(down ? m_buffer.size() : 0, extend);
}

// ---------- editing ----------

void MarkdownView::noteEdit() {
    m_modified = true;
    relayout();
    syncScrollBar();
    wxCommandEvent ev(TREEMK_EVT_EDIT, GetId());
    ev.SetEventObject(this);
    GetEventHandler()->ProcessEvent(ev);
}

void MarkdownView::deleteSelection() {
    if (!hasSelection()) {
        return;
    }
    auto [b, e] = selectionRange();
    m_buffer.remove(b, e - b);
    m_caret = b;
    m_selAnchor = kNoSel;
}

void MarkdownView::insertAtCaret(const std::string& utf8) {
    if (utf8.empty()) {
        return;
    }
    m_buffer.beginEdit();
    deleteSelection();
    m_buffer.insert(m_caret, utf8);
    m_caret += utf8.size();
    m_buffer.endEdit();
    noteEdit();
    Refresh();
}

void MarkdownView::undo() {
    if (!m_buffer.canUndo()) {
        return;
    }
    m_buffer.undo();
    m_caret = std::min(m_caret, m_buffer.size());
    m_selAnchor = kNoSel;
    relayout();
    syncScrollBar();
    Refresh();
}

void MarkdownView::redo() {
    if (!m_buffer.canRedo()) {
        return;
    }
    m_buffer.redo();
    m_caret = std::min(m_caret, m_buffer.size());
    m_selAnchor = kNoSel;
    relayout();
    syncScrollBar();
    Refresh();
}

// ---------- tasks.md ----------

void MarkdownView::setTaskState(std::size_t line, std::size_t stateStart,
                                const std::string& newState) {
    m_buffer.replace(m_buffer.lineStart(line) + stateStart, 1, newState);
}

std::vector<std::size_t> MarkdownView::directChildTaskLines(
    std::size_t line) const {
    std::vector<std::size_t> out;
    if (line >= m_buffer.lineCount()) {
        return out;
    }
    const int parentIndent = core::indentColumns(m_buffer.lineText(line));
    int childIndent = -1;
    for (std::size_t i = line + 1; i < m_buffer.lineCount(); ++i) {
        std::string_view text = m_buffer.lineText(i);
        const int indent = core::indentColumns(text);
        if (indent <= parentIndent) {
            break;
        }
        if (!core::isTaskItem(text)) {
            continue;
        }
        if (childIndent == -1) {
            childIndent = indent;
        }
        if (indent == childIndent) {
            out.push_back(i);
        }
    }
    return out;
}

std::size_t MarkdownView::parentTaskLine(std::size_t line) const {
    if (line == 0) {
        return kNoSel;
    }
    const int indent = core::indentColumns(m_buffer.lineText(line));
    for (std::size_t i = line - 1; i != static_cast<std::size_t>(-1); --i) {
        std::string_view text = m_buffer.lineText(i);
        if (core::indentColumns(text) < indent) {
            return core::isTaskItem(text) ? i : kNoSel;
        }
        if (i == 0) {
            break;
        }
    }
    return kNoSel;
}

void MarkdownView::updateAncestors(std::size_t line) {
    std::size_t parent = parentTaskLine(line);
    while (parent != kNoSel) {
        core::TaskItemInfo info =
            core::parseTaskItem(std::string(m_buffer.lineText(parent)));
        bool hasDone = false;
        bool hasPending = false;
        for (std::size_t child : directChildTaskLines(parent)) {
            core::TaskItemInfo c =
                core::parseTaskItem(std::string(m_buffer.lineText(child)));
            if (c.state == "x" || c.state == "X") {
                hasDone = true;
            } else if (c.state == ".") {
                hasDone = hasPending = true;
            } else {
                hasPending = true;
            }
        }
        std::string state = (hasDone && hasPending)   ? "."
                            : hasDone                 ? "X"
                                                      : " ";
        if (info.valid && info.state != state) {
            setTaskState(parent, info.stateStart, state);
        }
        parent = parentTaskLine(parent);
    }
}

void MarkdownView::uncheckDirectChildren(std::size_t line) {
    for (std::size_t child : directChildTaskLines(line)) {
        core::TaskItemInfo c =
            core::parseTaskItem(std::string(m_buffer.lineText(child)));
        if (c.valid && c.state != " ") {
            setTaskState(child, c.stateStart, " ");
        }
    }
}

void MarkdownView::toggleTask() {
    const std::size_t line = m_buffer.lineOfPos(m_caret);
    if (line >= m_buffer.lineCount()) {
        return;
    }
    const std::string text(m_buffer.lineText(line));
    if (!core::isTaskItem(text)) {
        return;
    }
    core::TaskItemInfo info = core::parseTaskItem(text);
    std::string state =
        (info.state == " " || info.state.empty()) ? "X" : " ";
    m_buffer.beginEdit();
    setTaskState(line, info.stateStart, state);
    if (state == " ") {
        uncheckDirectChildren(line);
    }
    updateAncestors(line);
    m_buffer.endEdit();
    noteEdit();
    Refresh();
}

// ---------- keys ----------

void MarkdownView::onChar(wxKeyEvent& event) {
    const wchar_t uc = event.GetUnicodeKey();
    if (uc == WXK_NONE || event.ControlDown() || event.AltDown()) {
        event.Skip();
        return;
    }
    const wxUniChar ch(uc);
    wxString ws;
    ws += ch;
    std::string utf8 = toUtf8(ws);

    const bool ctrlOff = !event.ControlDown() && !event.AltDown() &&
                         !event.MetaDown();
    const char c = utf8.size() == 1 ? utf8[0] : '\0';
    const char after = static_cast<char>(m_buffer.charAt(m_caret));

    if (ctrlOff && c && m_autoClose) {
        // skip-over
        if ((c == ')' || c == ']' || c == '}' || c == '`') && after == c) {
            setCaret(m_caret + 1, false);
            return;
        }
        const char* close = c == '('   ? ")"
                            : c == '[' ? "]"
                            : c == '{' ? "}"
                            : c == '`' ? "`"
                                       : nullptr;
        if (close) {
            m_buffer.beginEdit();
            if (hasSelection()) {
                auto [b, e] = selectionRange();
                m_buffer.insert(e, close);
                m_buffer.insert(b, std::string(1, c));
                m_selAnchor = kNoSel;
                m_caret = e + 1 + std::strlen(close);
            } else {
                const bool allow =
                    after == '\0' || after == '\n' ||
                    std::isspace(static_cast<unsigned char>(after)) ||
                    after == ')' || after == ']' || after == '}' ||
                    after == '`';
                if (allow) {
                    m_buffer.insert(m_caret, std::string(1, c) + close);
                    m_caret += 1;
                } else {
                    m_buffer.insert(m_caret, std::string(1, c));
                    m_caret += 1;
                }
            }
            m_buffer.endEdit();
            noteEdit();
            Refresh();
            return;
        }
        if (c && !std::iscntrl(static_cast<unsigned char>(c))) {
            deleteSelection();
            m_buffer.insertTyped(m_caret, c, 1);
            m_caret += 1;
            noteEdit();
            Refresh();
            return;
        }
    }
    deleteSelection();
    m_buffer.beginEdit();
    m_buffer.insert(m_caret, utf8);
    m_caret += utf8.size();
    m_buffer.endEdit();
    noteEdit();
    Refresh();
}

void MarkdownView::onKeyDown(wxKeyEvent& event) {
    const int code = event.GetKeyCode();
    const bool ctrl = event.ControlDown() || event.MetaDown();
    const bool shift = event.ShiftDown();

    if (ctrl) {
        switch (code) {
            case 'Z':
                shift ? redo() : undo();
                return;
            case 'Y':
                redo();
                return;
            case WXK_LEFT:
                setCaret(shift ? wordEnd(m_caret) : wordStart(m_caret),
                         shift);
                return;
            case WXK_RIGHT:
                setCaret(shift ? wordEnd(m_caret) : wordEnd(m_caret), shift);
                return;
            case WXK_HOME:
                setCaret(0, shift);
                return;
            case WXK_END:
                setCaret(m_buffer.size(), shift);
                return;
            case WXK_BACK: {
                if (hasSelection()) {
                    m_buffer.beginEdit();
                    deleteSelection();
                    m_buffer.endEdit();
                    noteEdit();
                } else {
                    const std::size_t target = wordStart(m_caret);
                    if (target < m_caret) {
                        m_buffer.beginEdit();
                        m_buffer.remove(target, m_caret - target);
                        m_caret = target;
                        m_buffer.endEdit();
                        noteEdit();
                    }
                }
                Refresh();
                return;
            }
            case WXK_DELETE: {
                if (hasSelection()) {
                    m_buffer.beginEdit();
                    deleteSelection();
                    m_buffer.endEdit();
                    noteEdit();
                } else {
                    const std::size_t target = wordEnd(m_caret);
                    if (target > m_caret) {
                        m_buffer.beginEdit();
                        m_buffer.remove(m_caret, target - m_caret);
                        m_buffer.endEdit();
                        noteEdit();
                    }
                }
                Refresh();
                return;
            }
            case ' ':
                toggleTask();
                return;
            case 'M':
                if (event.ShiftDown()) {
                    m_sourceMode = !m_sourceMode;
                    Refresh();
                    return;
                }
                break;
            case WXK_RETURN: {
                const std::size_t line = m_buffer.lineOfPos(m_caret);
                const std::size_t start = m_buffer.lineStart(line);
                if (start <= m_caret) {
                    auto hit = core::linkAt(m_buffer.lineText(line),
                                            m_caret - start);
                    if (hit.kind != core::LinkAtPos::Kind::None) {
                        wxCommandEvent ev(TREEMK_EVT_LINK, GetId());
                        ev.SetString(wxString::FromUTF8(hit.target));
                        ev.SetInt(static_cast<int>(hit.kind));
                        ev.SetEventObject(this);
                        GetEventHandler()->ProcessEvent(ev);
                        return;
                    }
                }
                break;
            }
            case WXK_UP:
                if (moveListItem(false)) {
                    return;
                }
                break;
            case WXK_DOWN:
                if (moveListItem(true)) {
                    return;
                }
                break;
            default:
                break;
        }
    }

    switch (code) {
        case WXK_LEFT:
            if (!shift) {
                m_selAnchor = kNoSel;
            }
            setCaret(wordStart(m_caret) == m_caret && hasSelection()
                         ? selectionRange().first
                         : [&] {
                               std::size_t p = m_caret;
                               if (p > 0) {
                                   --p;
                                   while (p > 0 && utf8Cont(static_cast<
                                                unsigned char>(
                                                m_buffer.charAt(p)))) {
                                       --p;
                                   }
                               }
                               return p;
                           }(),
                     shift);
            return;
        case WXK_RIGHT:
            if (!shift) {
                m_selAnchor = kNoSel;
            }
            setCaret([&] {
                std::size_t p = m_caret;
                if (p < m_buffer.size()) {
                    ++p;
                    while (p < m_buffer.size() &&
                           utf8Cont(static_cast<unsigned char>(
                               m_buffer.charAt(p)))) {
                        ++p;
                    }
                }
                return p;
            }(),
                     shift);
            return;
        case WXK_HOME: {
            const std::size_t line = m_buffer.lineOfPos(m_caret);
            const std::string_view text = m_buffer.lineText(line);
            std::size_t first = 0;
            while (first < text.size() &&
                   (text[first] == ' ' || text[first] == '\t')) {
                ++first;
            }
            const std::size_t start = m_buffer.lineStart(line);
            const std::size_t soft = start + first;
            setCaret(m_caret == soft ? start : soft, shift);
            return;
        }
        case WXK_END: {
            const std::size_t line = m_buffer.lineOfPos(m_caret);
            setCaret(m_buffer.lineEnd(line), shift);
            return;
        }
        case WXK_UP:
        case WXK_DOWN:
            moveVertical(code == WXK_DOWN, shift);
            return;
        case WXK_PAGEUP:
        case WXK_PAGEDOWN: {
            const int delta = (code == WXK_PAGEDOWN ? 1 : -1) *
                              (viewportHeight() - 40);
            m_scrollY = std::max(0, m_scrollY + delta);
            clampScroll();
            syncScrollBar();
            Refresh();
            return;
        }
        case WXK_RETURN:
            onEnter();
            return;
        case WXK_TAB:
            onTab(shift);
            return;
        case WXK_BACK: {
            m_buffer.beginEdit();
            if (hasSelection()) {
                deleteSelection();
            } else if (m_caret > 0) {
                std::size_t p = m_caret - 1;
                while (p > 0 &&
                       utf8Cont(static_cast<unsigned char>(
                           m_buffer.charAt(p)))) {
                    --p;
                }
                m_buffer.remove(p, m_caret - p);
                m_caret = p;
            }
            m_buffer.endEdit();
            noteEdit();
            Refresh();
            return;
        }
        case WXK_DELETE: {
            m_buffer.beginEdit();
            if (hasSelection()) {
                deleteSelection();
            } else if (m_caret < m_buffer.size()) {
                std::size_t p = m_caret + 1;
                while (p < m_buffer.size() &&
                       utf8Cont(static_cast<unsigned char>(
                           m_buffer.charAt(p)))) {
                    ++p;
                }
                m_buffer.remove(m_caret, p - m_caret);
            }
            m_buffer.endEdit();
            noteEdit();
            Refresh();
            return;
        }
        default:
            break;
    }
    event.Skip();
}

void MarkdownView::onEnter() {
    const std::size_t line = m_buffer.lineOfPos(m_caret);
    const std::string text(m_buffer.lineText(line));
    const bool atEnd = m_caret >= m_buffer.lineEnd(line);

    m_buffer.beginEdit();
    deleteSelection();

    auto insertContinue = [&](const std::string& suffix) {
        m_buffer.insert(m_caret, suffix);
        m_caret += suffix.size();
    };

    if (!m_autoIndent) {
        m_buffer.insert(m_caret, "\n");
        m_caret += 1;
    } else if (atEnd && core::isTaskItem(text)) {
        core::TaskItemInfo info = core::parseTaskItem(text);
        if (info.content.empty()) {
            const std::size_t start = m_buffer.lineStart(line);
            m_buffer.remove(start, text.size());
            m_buffer.insert(start, "\n");
            m_caret = start + 1;
        } else {
            insertContinue("\n" + info.indent + info.marker + " [ ] ");
        }
    } else if (atEnd && core::isListItem(text)) {
        core::ListItemInfo info = core::parseListItem(text);
        if (info.content.empty()) {
            const std::size_t start = m_buffer.lineStart(line);
            m_buffer.remove(start, text.size());
            m_buffer.insert(start, "\n");
            m_caret = start + 1;
        } else {
            std::string marker = info.marker;
            if (info.ordered) {
                marker = std::to_string(
                             std::atoi(marker.substr(0, marker.size() - 1)
                                           .c_str()) +
                             1) +
                       ".";
            }
            insertContinue("\n" + info.indent + marker + " ");
        }
    } else {
        const std::size_t first = text.find_first_not_of(" \t");
        const std::size_t indent = first == std::string::npos ? 0 : first;
        insertContinue("\n" + std::string(indent, ' '));
    }
    m_buffer.endEdit();
    m_selAnchor = kNoSel;
    noteEdit();
    ensureCaretVisible();
    Refresh();
}

void MarkdownView::onTab(bool shift) {
    const std::size_t line = m_buffer.lineOfPos(m_caret);
    const std::string text(m_buffer.lineText(line));
    const std::size_t start = m_buffer.lineStart(line);

    if (core::isListItem(text)) {
        m_buffer.beginEdit();
        if (!shift) {
            m_buffer.insert(start, "  ");
            m_caret += 2;
        } else {
            std::size_t remove = 0;
            while (remove < 2 && remove < text.size() &&
                   (text[remove] == ' ' || text[remove] == '\t')) {
                ++remove;
            }
            if (remove) {
                m_buffer.remove(start, remove);
                m_caret = std::max(start, m_caret - remove);
            }
        }
        m_buffer.endEdit();
        noteEdit();
        Refresh();
        return;
    }

    m_buffer.beginEdit();
    deleteSelection();
    m_buffer.insert(m_caret, shift ? "" : "\t");
    if (!shift) {
        m_caret += 1;
    }
    m_buffer.endEdit();
    noteEdit();
    Refresh();
}

bool MarkdownView::moveListItem(bool down) {
    const std::size_t line = m_buffer.lineOfPos(m_caret);
    if (line >= m_buffer.lineCount()) {
        return false;
    }
    const std::size_t other = down ? line + 1 : line - 1;
    if (down ? other >= m_buffer.lineCount() : line == 0) {
        return false;
    }
    const std::string cur(m_buffer.lineText(line));
    const std::string nxt(m_buffer.lineText(other));
    if (!core::isListItem(cur) || !core::isListItem(nxt)) {
        return false;
    }
    if (core::indentColumns(nxt) < core::indentColumns(cur)) {
        return false;
    }
    const std::size_t rel = m_caret - m_buffer.lineStart(line);
    const std::size_t startTop = m_buffer.lineStart(line);
    const std::size_t startBottom = m_buffer.lineStart(other);
    m_buffer.beginEdit();
    // Replace bottom line first so the top line's offset stays valid.
    m_buffer.replace(startBottom, nxt.size(), cur);
    m_buffer.replace(startTop, cur.size(), nxt);
    m_buffer.endEdit();
    m_caret = m_buffer.lineStart(other) +
              std::min(rel, m_buffer.lineText(other).size());
    noteEdit();
    Refresh();
    return true;
}

// ---------- clipboard ----------

void MarkdownView::doCopy(bool cut) {
    if (!hasSelection()) {
        return;
    }
    auto [b, e] = selectionRange();
    if (wxTheClipboard->Open()) {
        wxTheClipboard->SetData(new wxTextDataObject(
            wxString::FromUTF8(m_buffer.substring(b, e - b))));
        wxTheClipboard->Close();
    }
    if (cut) {
        m_buffer.beginEdit();
        deleteSelection();
        m_buffer.endEdit();
        noteEdit();
        Refresh();
    }
}

void MarkdownView::doPaste() {
    if (!wxTheClipboard->Open()) {
        return;
    }
    wxTextDataObject data;
    const bool ok = wxTheClipboard->GetData(data);
    wxTheClipboard->Close();
    if (ok) {
        std::string utf8 = toUtf8(data.GetText());
        std::string cleaned;
        cleaned.reserve(utf8.size());
        for (char ch : utf8) {
            if (ch != '\r') {
                cleaned.push_back(ch);
            }
        }
        insertAtCaret(cleaned);
    }
}

void MarkdownView::gotoLine(std::size_t line, std::size_t column) {
    if (line >= m_buffer.lineCount()) {
        line = m_buffer.lineCount() ? m_buffer.lineCount() - 1 : 0;
    }
    const std::size_t end = m_buffer.lineEnd(line);
    setCaret(std::min(m_buffer.lineStart(line) + column, end), false);
}

MarkdownView::TaskBox MarkdownView::taskBoxAt(std::size_t line) const {
    TaskBox box;
    if (line >= m_buffer.lineCount()) {
        return box;
    }
    const std::string_view text = m_buffer.lineText(line);
    if (!core::isTaskItem(text)) {
        return box;
    }
    core::TaskItemInfo info = core::parseTaskItem(std::string(text));
    box.state = info.state.empty() ? ' ' : info.state[0];
    const LineStyle style = styleForLine(line);
    // x: measure to the '[' of the checkbox; y: within the line.
    const std::size_t bracket = text.find('[');
    std::string_view prefix = text.substr(0, bracket == std::string_view::npos
                                                ? text.size()
                                                : bracket);
    box.x = kMarginX + (m_measurer ? m_measurer->textWidth(prefix, style) : 0);
    box.size = m_measurer ? m_measurer->lineHeight(style) - 8 : 12;
    if (box.size < 8) {
        box.size = 12;
    }
    return box;
}

std::vector<MarkdownView::Seg> MarkdownView::inlineCodeSegments(
    std::size_t line) const {
    std::vector<Seg> out;
    if (line >= m_buffer.lineCount()) {
        return out;
    }
    const std::string_view text = m_buffer.lineText(line);
    const std::size_t base = m_buffer.lineStart(line);
    const LineStyle style = styleForLine(line);
    if (style == LineStyle::Code || style == LineStyle::FencedMeta) {
        return out;  // whole line already mono
    }
    for (const core::Match& m :
         core::MarkdownPatterns::inlineCode().findAll(text)) {
        out.push_back({base + m.start(), m.end() - m.start(), Seg::Kind::Code});
    }
    return out;
}

void MarkdownView::drawBlockDecorations(wxDC& dc, std::size_t line, int acc) {
    const std::string_view text = m_buffer.lineText(line);
    // Blockquote vertical bars (S3.4): draw per nesting level.
    core::Match q = core::MarkdownPatterns::blockquote().match(text);
    if (!q.empty()) {
        const std::size_t levels = q.group(0).size();  // includes trailing sp.
        (void)levels;
        int bars = 0;
        for (char c : q.group(0)) {
            if (c == '>') {
                ++bars;
            }
        }
        const int lh = m_lines[line].visual.empty()
                           ? 0
                           : m_measurer->lineHeight(styleForLine(line));
        dc.SetPen(wxPen(m_theme.blockquote, 3));
        for (int b = 0; b < bars; ++b) {
            const int x = kMarginX + 4 + b * 10;
            dc.DrawLine(x, acc + 2, x, acc + lh - 2);
        }
    }
    // Horizontal rule: draw a line across when the line is just a rule.
    if (core::isHrule(text) && line < m_lines.size() &&
        !m_lines[line].visual.empty()) {
        const int lh = m_measurer->lineHeight(styleForLine(line));
        const int y = acc + lh / 2;
        dc.SetPen(wxPen(m_theme.border, 1));
        dc.DrawLine(kMarginX, y, GetClientSize().x - kScrollBarWidth - kMarginX,
                    y);
    }
    // Drawn task checkbox (specs/tasks.md; S3.5).
    const TaskBox box = taskBoxAt(line);
    if (box.size > 0 && line < m_lines.size()) {
        const int lh = m_measurer->lineHeight(styleForLine(line));
        const int by = acc + (lh - box.size) / 2;
        // Mask the literal "[x]" source text, then draw the box in its place
        // (source stays truth in the buffer; caret math unaffected).
        dc.SetBrush(m_theme.background);
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.DrawRectangle(static_cast<int>(box.x) - 2, by - 2, box.size + 6,
                         box.size + 4);
        dc.SetPen(wxPen(m_theme.secondary, 1));
        dc.SetBrush(*wxTRANSPARENT_BRUSH);
        dc.DrawRectangle(static_cast<int>(box.x), by, box.size, box.size);
        if (box.state == 'x' || box.state == 'X') {
            dc.SetPen(wxPen(m_theme.listMarker, 2));
            dc.DrawLine(static_cast<int>(box.x) + 2, by + box.size / 2,
                        static_cast<int>(box.x) + box.size / 2,
                        by + box.size - 3);
            dc.DrawLine(static_cast<int>(box.x) + box.size / 2,
                        by + box.size - 3, static_cast<int>(box.x) + box.size - 2,
                        by + 2);
        } else if (box.state == '.') {
            dc.SetBrush(m_theme.listMarker);
            dc.DrawRectangle(static_cast<int>(box.x) + 3, by + 3, box.size - 6,
                             box.size - 6);
        }
    }
}

bool MarkdownView::jumpToHeading(const std::string& anchor) {
    if (anchor.empty()) {
        return false;
    }
    for (std::size_t i = 0; i < m_buffer.lineCount(); ++i) {
        core::Match m =
            core::MarkdownPatterns::heading().match(m_buffer.lineText(i));
        if (!m.empty() && core::headingSlug(std::string(m.group(2))) == anchor) {
            gotoLine(i);
            return true;
        }
    }
    return false;
}

// ---------- mouse/events ----------

void MarkdownView::onMouseDown(wxMouseEvent& event) {
    SetFocus();
    // Checkbox hit-test first (tasks.md §3: click within box toggles).
    const std::size_t posGuess =
        std::min(posFromXY(event.GetPosition()), m_buffer.size());
    {
        const std::size_t line = m_buffer.lineOfPos(posGuess);
        const TaskBox box = taskBoxAt(line);
        if (box.size > 0) {
            const int yTop = lineYOffset(line) - m_scrollY;
            const int x0 = static_cast<int>(box.x) - 3 - kMarginX + kMarginX;
            const wxPoint p = event.GetPosition();
            if (p.x >= x0 - 3 && p.x <= x0 + box.size + 3 && p.y >= yTop &&
                p.y <= yTop + box.size + (line < m_lines.size()
                                              ? m_lines[line].height - box.size
                                              : 0)) {
                m_caret = m_buffer.lineStart(line);
                toggleTask();
                return;
            }
        }
    }
    m_caret = std::min(posFromXY(event.GetPosition()), m_buffer.size());
    if (event.ControlDown() || event.MetaDown()) {
        const std::size_t line = m_buffer.lineOfPos(m_caret);
        const std::size_t start = m_buffer.lineStart(line);
        auto hit = core::linkAt(m_buffer.lineText(line), m_caret - start);
        if (hit.kind != core::LinkAtPos::Kind::None) {
            wxCommandEvent ev(TREEMK_EVT_LINK, GetId());
            ev.SetString(wxString::FromUTF8(hit.target));
            ev.SetInt(static_cast<int>(hit.kind));
            ev.SetEventObject(this);
            GetEventHandler()->ProcessEvent(ev);
            return;
        }
    }
    if (event.GetClickCount() == 2) {
        selectWordAt(m_caret);
        Refresh();
        return;
    }
    if (!event.ShiftDown()) {
        m_selAnchor = kNoSel;
    } else if (m_selAnchor == kNoSel) {
        m_selAnchor = m_caret;
    }
    if (!event.ShiftDown()) {
        m_dragging = true;
        m_selAnchor = m_caret;  // drag extends from the press point
    }
    m_buffer.resetTyping();
    Refresh();
}

void MarkdownView::onMouseMotion(wxMouseEvent& event) {
    if (!m_dragging || !event.Dragging()) {
        // Hand cursor while hovering a link span (S2.2).
        const std::size_t pos = posFromXY(event.GetPosition());
        const std::size_t line = m_buffer.lineOfPos(pos);
        const bool overLink =
            core::linkAt(m_buffer.lineText(line),
                         pos - m_buffer.lineStart(line))
                    .kind != core::LinkAtPos::Kind::None;
        if (overLink != m_hoverLink) {
            m_hoverLink = overLink;
            SetCursor(overLink ? wxCursor(wxCURSOR_HAND)
                               : wxCursor(wxCURSOR_ARROW));
        }
        return;
    }
    if (m_selAnchor == kNoSel) {
        m_selAnchor = m_caret;
    }
    m_caret = posFromXY(event.GetPosition());
    Refresh();
}

void MarkdownView::onMouseUp(wxMouseEvent&) {
    if (m_dragging && m_selAnchor == m_caret) {
        m_selAnchor = kNoSel;
    }
    m_dragging = false;
    Refresh();
}

void MarkdownView::onWheel(wxMouseEvent& event) {
    const int step = 3 * m_measurer->lineHeight(LineStyle::Text);
    m_scrollY += event.GetWheelRotation() > 0 ? -step : step;
    clampScroll();
    syncScrollBar();
    Refresh();
}

void MarkdownView::onScroll(wxScrollEvent& event) {
    m_scrollY = event.GetPosition();
    clampScroll();
    Refresh();
}

void MarkdownView::onSetFocus(wxFocusEvent& event) {
    m_caretVisible = true;
    m_caretTimer.Start(500);
    Refresh();
    event.Skip();
}

void MarkdownView::onKillFocus(wxFocusEvent& event) {
    m_caretTimer.Stop();
    m_dragging = false;
    Refresh();
    event.Skip();
}

void MarkdownView::onCaretTimer(wxTimerEvent&) {
    m_caretVisible = !m_caretVisible;
    Refresh();
}

void MarkdownView::onSize(wxSizeEvent& event) {
    const wxSize size = GetClientSize();
    m_scrollBar->SetSize(size.x - kScrollBarWidth, 0, kScrollBarWidth,
                         size.y);
    m_lineHashes.clear();  // width changed: force full re-wrap
    relayout();
    clampScroll();
    syncScrollBar();
    Refresh();
    event.Skip();
}

// ---------- painting ----------

void MarkdownView::drawTextRun(wxDC& dc, std::string_view utf8, int y, int x,
                               const wxFont& font, const wxColour& colour) {
    if (utf8.empty()) {
        return;
    }
    dc.SetFont(font);
    dc.SetTextForeground(colour);
    dc.DrawText(wxString::FromUTF8(utf8.data(), utf8.size()), x, y);
}

void MarkdownView::drawLinkUnderlines(wxDC& dc) {
    dc.SetPen(wxPen(m_theme.link, 1));
    int acc = 2 - m_scrollY;
    const int clientH = GetClientSize().y;
    for (std::size_t i = 0; i < m_lines.size(); ++i) {
        const LineMetrics& lm = m_lines[i];
        const LineStyle style = styleForLine(i);
        const int lh = m_measurer->lineHeight(style);
        if (acc + lh > 0 && acc < clientH) {
            for (const core::LinkAtPos& span :
                 core::linkSpans(m_buffer.lineText(i))) {
                const std::size_t sEnd = span.start + span.length;
                for (const VisualLine& vl : lm.visual) {
                    const std::size_t vEnd = vl.start + vl.length;
                    if (sEnd <= vl.start || span.start >= vEnd) {
                        continue;
                    }
                    const std::size_t a = std::max(vl.start, span.start);
                    const std::size_t b = std::min(vEnd, sEnd);
                    std::string_view seg =
                        std::string_view(m_buffer.text()).substr(vl.start,
                                                                 vl.length);
                    const int xa = kMarginX + m_measurer->xOfCodepoint(
                        seg, codepointIndexOf(seg, a - vl.start), style);
                    const int xb = kMarginX + m_measurer->xOfCodepoint(
                        seg, codepointIndexOf(seg, b - vl.start), style);
                    const int y = acc + vl.y + lh - 3;
                    dc.DrawLine(xa, y, std::max(xa + 1, xb), y);
                }
            }
        }
        acc += lm.height;
    }
}

void MarkdownView::drawSpanColors(wxDC& dc, std::string_view seg,
                                  const LineMetrics& lm, LineStyle style,
                                  int vy, std::size_t segLocalBegin,
                                  std::size_t segLocalEnd,
                                  bool revealMarkers) const {
    // Overdraw code/link/marker spans with theme colors. Same font => exact
    // glyph registration over the base run; metrics never change (emphasis
    // bold/italic deferred with the S3.3 visibility model decision).
    for (const core::StyledSpan& sp : lm.spans) {
        wxColour c;
        switch (sp.kind) {
            case core::SpanKind::Code:
                c = m_theme.code;
                break;
            case core::SpanKind::LinkText:
                c = m_theme.link;
                break;
            case core::SpanKind::Marker:
                // Fade model (S3.3): away from the caret the markers are
                // painted like the background — visually hidden, physically
                // present (metrics/caret math untouched).
                c = revealMarkers ? m_theme.subtleMarkup : m_theme.background;
                break;
            default:
                continue;
        }
        const std::size_t sEnd = sp.start + sp.length;
        if (sp.start >= segLocalEnd || sEnd <= segLocalBegin) {
            continue;
        }
        const std::size_t a = std::max(sp.start, segLocalBegin);
        const std::size_t b = std::min(sEnd, segLocalEnd);
        const std::string_view sub = seg.substr(a - segLocalBegin, b - a);
        const int x = kMarginX + m_measurer->xOfCodepoint(
            seg, codepointIndexOf(seg, a - segLocalBegin), style);
        dc.SetTextForeground(c);
        dc.SetFont(m_measurer->font(style));
        dc.DrawText(wxString::FromUTF8(sub.data(), sub.size()), x, vy);
    }
}

void MarkdownView::drawFindUnderlines(wxDC& dc) {
    if (m_matches.empty()) {
        return;
    }
    dc.SetPen(wxPen(m_theme.heading, 2));
    for (const auto& [b, e] : m_matches) {
        const std::size_t lineB = m_buffer.lineOfPos(b);
        if (lineB >= m_lines.size()) {
            continue;
        }
        const int y = lineYOffset(lineB) - m_scrollY +
                      m_measurer->lineHeight(styleForLine(lineB)) - 2;
        if (y < 0 || y > GetClientSize().y) {
            continue;
        }
        // simple: underline from x(b) to x(e) assuming same visual line
        int xb = kMarginX;
        int xe = xb;
        for (const VisualLine& vl : m_lines[lineB].visual) {
            if (b >= vl.start && b <= vl.start + vl.length) {
                std::string_view seg =
                    std::string_view(m_buffer.text()).substr(vl.start,
                                                             vl.length);
                xb += m_measurer->xOfCodepoint(
                    seg, codepointIndexOf(seg, b - vl.start),
                    styleForLine(lineB));
            }
            if (e >= vl.start && e <= vl.start + vl.length) {
                std::string_view seg =
                    std::string_view(m_buffer.text()).substr(vl.start,
                                                             vl.length);
                xe += m_measurer->xOfCodepoint(
                    seg, codepointIndexOf(seg, e - vl.start),
                    styleForLine(lineB));
            }
        }
        if (xe > xb) {
            dc.DrawLine(xb, y, xe, y);
        }
    }
}

void MarkdownView::onPaint(wxPaintEvent&) {
    wxAutoBufferedPaintDC dc(this);
    dc.SetBackground(wxBrush(m_theme.background));
    dc.Clear();

    const int clientH = GetClientSize().y;
    const auto [selB, selE] = selectionRange();
    const bool sel = hasSelection();

    int acc = 2 - m_scrollY;
    for (std::size_t i = 0; i < m_lines.size(); ++i) {
        const LineMetrics& lm = m_lines[i];
        const LineStyle style = styleForLine(i);
        const int lh = m_measurer->lineHeight(style);
        const bool visible = acc + lm.height > 0 && acc < clientH;
        if (visible) {
            if (style == LineStyle::Code || style == LineStyle::FencedMeta) {
                dc.SetBrush(m_theme.codeBackground);
                dc.SetPen(*wxTRANSPARENT_PEN);
                dc.DrawRectangle(kMarginX - 4, acc,
                                 GetClientSize().x - 2 * (kMarginX - 4) -
                                     kScrollBarWidth,
                                 lm.height);
            }
            drawBlockDecorations(dc, i, acc);
            wxColour fg = m_theme.text;
            if (isHeadingStyle(style)) {
                fg = m_theme.heading;
            } else if (style == LineStyle::Code ||
                       style == LineStyle::FencedMeta) {
                fg = m_theme.code;
            }
            const std::string_view full = m_buffer.text();
            const std::vector<Seg> codeSegs = inlineCodeSegments(i);
            for (const VisualLine& vl : lm.visual) {
                // inline code backgrounds for this visual line
                for (const Seg& seg : codeSegs) {
                    const std::size_t sEnd = seg.start + seg.length;
                    if (sEnd <= vl.start || seg.start >= vl.start + vl.length) {
                        continue;
                    }
                    const std::size_t a = std::max(vl.start, seg.start);
                    const std::size_t b = std::min(vl.start + vl.length, sEnd);
                    std::string_view segAll =
                        full.substr(vl.start, vl.length);
                    const int xa = kMarginX + m_measurer->xOfCodepoint(
                        segAll, codepointIndexOf(segAll, a - vl.start), style);
                    const int xb = kMarginX + m_measurer->xOfCodepoint(
                        segAll, codepointIndexOf(segAll, b - vl.start), style);
                    dc.SetBrush(m_theme.codeBackground);
                    dc.SetPen(*wxTRANSPARENT_PEN);
                    dc.DrawRectangle(xa, acc + vl.y, std::max(2, xb - xa), lh);
                }
                const int vy = acc + vl.y;
                std::string_view seg = full.substr(vl.start, vl.length);
                if (sel && vl.start < selE && vl.start + vl.length > selB) {
                    const std::size_t a = std::max(vl.start, selB);
                    const std::size_t b = std::min(vl.start + vl.length, selE);
                    const std::size_t segBase = vl.start;
                    const int xa =
                        kMarginX +
                        m_measurer->xOfCodepoint(
                            seg, codepointIndexOf(seg, a - segBase), style);
                    const int xb =
                        kMarginX +
                        m_measurer->xOfCodepoint(
                            seg, codepointIndexOf(seg, b - segBase), style);
                    dc.SetBrush(m_theme.selection);
                    dc.SetPen(*wxTRANSPARENT_PEN);
                    dc.DrawRectangle(xa, vy, std::max(1, xb - xa), lh);
                    if (a > segBase) {
                        drawTextRun(dc, seg.substr(0, a - segBase), vy, kMarginX,
                                    m_measurer->font(style), fg);
                    }
                    drawTextRun(dc, seg.substr(b - segBase), vy, xb,
                                m_measurer->font(style), fg);
                    drawTextRun(dc, full.substr(a, b - a), vy, xa,
                                m_measurer->font(style), m_theme.selectionText);
                } else {
                    drawTextRun(dc, seg, vy, kMarginX, m_measurer->font(style),
                                fg);
                }
                if (!lm.spans.empty()) {
                    const std::size_t segLocalBegin =
                        vl.start - m_buffer.lineStart(i);
                    const std::size_t lineStart = m_buffer.lineStart(i);
                    const std::size_t lineStop = m_buffer.lineEnd(i);
                    const bool active =
                        m_caret >= lineStart && m_caret <= lineStop;
                    const bool selTouch =
                        sel && selB <= lineStop && selE >= lineStart;
                    drawSpanColors(dc, seg, lm, style, vy, segLocalBegin,
                                   segLocalBegin + vl.length,
                                   m_sourceMode || active || selTouch);
                }
            }
        }
        acc += lm.height;
    }

    if (m_linkUnderlines) {
        drawLinkUnderlines(dc);
    }
    drawFindUnderlines(dc);

    if (m_caretVisible && HasFocus()) {
        const wxPoint cp = caretPixel();
        dc.SetPen(wxPen(m_theme.caret, 2));
        dc.DrawLine(cp.x, cp.y, cp.x,
                    cp.y + m_measurer->lineHeight(
                               styleForLine(m_buffer.lineOfPos(m_caret))));
    }
}

// ---------- find ----------

void MarkdownView::setQuery(const wxString& pattern) {
    m_matches.clear();
    if (!pattern.empty()) {
        const core::Regex re(toUtf8(pattern));
        if (re.valid()) {
            for (const core::Match& m : re.findAll(m_buffer.text())) {
                m_matches.emplace_back(m.start(), m.end());
            }
        }
    }
    Refresh();
}

bool MarkdownView::gotoMatch(bool backwards) {
    if (m_matches.empty()) {
        return false;
    }
    const std::size_t from = m_caret;
    bool moved = false;
    if (!backwards) {
        for (const auto& [b, e] : m_matches) {
            if (b >= from + (hasSelection() ? 0 : 1)) {
                m_caret = b;
                moved = true;
                break;
            }
        }
        if (!moved) {
            m_caret = m_matches.front().first;  // wrap
        }
    } else {
        for (auto it = m_matches.rbegin(); it != m_matches.rend(); ++it) {
            if (it->first < from) {
                m_caret = it->first;
                moved = true;
                break;
            }
        }
        if (!moved) {
            m_caret = m_matches.back().first;  // wrap
        }
    }
    m_selAnchor = kNoSel;
    relayout();
    ensureCaretVisible();
    Refresh();
    return true;
}

bool MarkdownView::findNext(const wxString& pattern, bool backwards) {
    setQuery(pattern);
    return gotoMatch(backwards);
}

}  // namespace treemk::ui
