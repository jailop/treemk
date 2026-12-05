#pragma once

#include <wx/wx.h>

#include <memory>
#include <string>
#include <atomic>
#include <mutex>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "treemk/markdown.hpp"
#include "treemk/prerender.hpp"
#include "treemk/predict.hpp"
#include "treemk/tables.hpp"
#include "ui/editor/Layout.hpp"
#include "ui/editor/TextBuffer.hpp"
#include "ui/theme/ThemeTokens.hpp"

namespace treemk::ui {

wxDECLARE_EVENT(TREEMK_EVT_EDIT, wxCommandEvent);
wxDECLARE_EVENT(TREEMK_EVT_LINK, wxCommandEvent);  // GetString() = raw target

class WxMeasurer;

// Unified markdown editing widget (plan D1, spiral S1 tier): owner-drawn over
// TextBuffer + wrapLine. Styled lines (headings, fenced code), caret,
// selection, scroll, keyboard per docs/specs/keys.md, task toggle per
// docs/specs/tasks.md. Inline images/tables arrive S3/S4.
class MarkdownView : public wxControl {
public:
    MarkdownView(wxWindow* parent, const ThemeTokens& theme);
    ~MarkdownView() override;

    void loadText(std::string_view text, bool hadBom = false);
    const std::string& text() const { return m_buffer.text(); }
    bool saveFile(const wxString& path);
    const wxString& filePath() const { return m_path; }
    void setFilePath(const wxString& path) {
        if (path == m_path) {
            return;
        }
        m_path = path;
        // Relative image paths were resolved against the old (possibly
        // empty) document path during the last layout; re-run it so
        // image blocks resolve against this file now that it is known.
        m_lineHashes.clear();
        relayout();
        Refresh();
    }
    bool isModified() const {
        return m_modified || m_buffer.revision() != m_savedRevision;
    }
    void markSaved() {
        m_modified = false;
        m_savedRevision = m_buffer.revision();
    }

    void setTheme(const ThemeTokens& theme);
    void setFonts(const wxFont& body, const wxFont& mono);
    void setOptions(bool autoIndent, bool autoClose) {
        m_autoIndent = autoIndent;
        m_autoClose = autoClose;
    }

    // Live search: setQuery highlights all matches (no caret move);
    // gotoMatch steps with wrap. findNext does both (dialog path).
    void setQuery(const wxString& pattern);
    bool gotoMatch(bool backwards);
    bool findNext(const wxString& pattern, bool backwards);
    bool hasSearch() const { return !m_matches.empty(); }
    std::size_t matchCount() const { return m_matches.size(); }
    void clearSearch() {
        m_matches.clear();
        Refresh();
    }

    // Line break/join (keys.md §10). breakLines hard-wraps lines longer
    // than `columns` codepoints at the last space before the limit (Qt
    // parity); joinLines joins selected lines with spaces, or with no
    // selection merges paragraph continuation lines across single newlines.
    void breakLines(int columns);
    void joinLines();

    // Replace against the active query (last setQuery pattern).
    // replaceCurrent substitutes the match at/after the caret and advances
    // the caret to the next match; replaceAll substitutes every match in one
    // undo step. Both return the number of matches remaining after the edit.
    std::size_t replaceCurrent(const wxString& replacement);
    std::size_t replaceAll(const wxString& replacement);



    wxPoint caretPixelForTest() const { return caretPixel(); }
    void gotoLine(std::size_t line, std::size_t column = 0);
    // Jump caret to the heading whose slug matches (links.md §1/§6).
    bool jumpToHeading(const std::string& anchor);
    void setLinkUnderlines(bool on) { m_linkUnderlines = on; }
    // Live-preview syntax fading (S3.3 v1): markers of non-active lines are
    // painted in background color (metrics unchanged); caret/selection line
    // always reveals them. Ctrl+Shift+M toggles full source mode.
    void setSourceMode(bool on) {
        m_sourceMode = on;
        relayout();
        Refresh();
    }
    bool sourceMode() const { return m_sourceMode; }
    // Pre-render pipeline locations (plan S5/D2): cache dir + tool dir.
    // Empty toolDir => no node available => formulas stay raw text.
    void setPrerenderPaths(const wxString& cacheRoot,
                           const wxString& toolDir);
    // Public drop entry (used by the file drop target).
    void dropFiles(const std::vector<wxString>& paths);
    // Insert literal text at the caret (formula dialog, S5.5).
    void insertText(const std::string& utf8) { insertAtCaret(utf8); }
    // Word/char counts for the status bar (S7.5).
    core::DocCounts counts() const { return core::countDocument(text()); }
    // Word prediction (S6.6): ghost text after the caret; Tab accepts.
    void setPredictor(const treemk::core::predict::WordPredictor* p,
                      bool enabled) {
        m_predictor = p;
        m_predictEnabled = enabled;
        if (!enabled) {
            m_ghost.clear();
            Refresh();
        }
    }

private:
    struct LineMetrics {
        std::vector<VisualLine> visual;
        int height = 0;
        std::vector<core::StyledSpan> spans;  // inline styling (line-local)
        int table = -1;     // index into m_tables; -1 = plain line
        int tableRow = -1;  // row index within that block
        bool imageLine = false;
        wxString imagePath;   // resolved absolute file (empty = not found)
        wxSize imageSize;     // displayed size (px) for image lines
        int diagram = -1;     // index into m_diagrams (block $$ / mermaid);
                              // -2 = hidden continuation line of a diagram
    };

    struct TableColumn {
        int width = 0;  // px, content + padding
    };
    // One visual row of the table: per-column wrapped cell fragments
    // (S8b word-wrap) + the pixel height the layout gives its line.
    struct RowRender {
        std::vector<std::vector<core::CellFragment>> byCol;
        int height = 0;  // px; >= lineHeight(Text)
    };
    struct RenderedTable {
        core::TableBlock block;
        std::vector<TableColumn> cols;
        std::vector<RowRender> rows;  // parallel to block.rows
        int x0 = 0;       // left pixel of the table
        int totalWidth = 0;
    };

    // A pre-rendered TeX block or Mermaid diagram occupying whole lines.
    struct Diagram {
        core::prerender::Kind kind;
        std::string source;
        bool display = true;
        std::size_t startLine = 0;
        std::size_t endLine = 0;
        std::string key;
    };

    void relayout();
    void reserveBlockHeights();
    bool wrapNeedsFull(const std::vector<std::uint64_t>& oldHashes,
                       const std::vector<std::uint64_t>& newHashes,
                       std::vector<std::size_t>& changed) const;
    void recomputeFenceState();
    void detectBlocks();
    void detectDiagrams();
    void computeTableGeometry(RenderedTable& t) const;
    int tableXForPos(const LineMetrics& lm, std::size_t line,
                     std::size_t byte) const;
    // y (px) of the fragment row containing `byte`, relative to the line top.
    int tableYForPos(const LineMetrics& lm, std::size_t line,
                     std::size_t byte) const;
    std::size_t tablePosForX(const LineMetrics& lm, std::size_t line,
                             int x, int yInLine) const;
    int imageDisplayHeight(const wxString& path, int availWidth) const;
    LineStyle styleForLine(std::size_t line) const;
    int totalHeight() const;
    int viewportHeight() const;
    void clampScroll();
    void syncScrollBar();
    void ensureCaretVisible();
    std::size_t posFromXY(wxPoint pt) const;
    wxPoint caretPixel() const;
    int lineYOffset(std::size_t line) const;  // doc coords, above line top

    bool hasSelection() const;
    std::pair<std::size_t, std::size_t> selectionRange() const;
    void setCaret(std::size_t pos, bool extend);
    void selectWordAt(std::size_t pos);
    std::size_t wordStart(std::size_t pos) const;
    std::size_t wordEnd(std::size_t pos) const;
    void moveVertical(bool down, bool extend);

    void noteEdit();
    void insertAtCaret(const std::string& utf8);
    void insertAtCaret(const wxString& text);
    void deleteSelection();
    void undo();
    void redo();

    void onEnter();
    void onTab(bool shift);
    bool moveListItem(bool down);
    void toggleTask();
    // tasks.md §2–§5
    void setTaskState(std::size_t line, std::size_t stateStart,
                      const std::string& newState);
    void updateAncestors(std::size_t line);
    void uncheckDirectChildren(std::size_t line);
    std::size_t parentTaskLine(std::size_t line) const;
    std::vector<std::size_t> directChildTaskLines(std::size_t line) const;

    void doCopy(bool cut);
    void doPaste();

    void onPaint(wxPaintEvent& event);
    void onSize(wxSizeEvent& event);
    void onKeyDown(wxKeyEvent& event);
    void onChar(wxKeyEvent& event);
    void onMouseDown(wxMouseEvent& event);
    void onMouseMotion(wxMouseEvent& event);
    void onMouseUp(wxMouseEvent& event);
    void onWheel(wxMouseEvent& event);
    struct ImageBag {
        std::mutex mu;
        std::vector<std::pair<std::string, std::shared_ptr<wxImage>>> done;
        std::vector<std::string> failed;
    };
    void onDropFiles(const std::vector<wxString>& paths);
    void insertDroppedFiles(const std::vector<wxString>& paths);
    void pasteImage();
    void pollImages(wxTimerEvent& event);
    void requestImageLoad(const wxString& path);
    void requestPrerender(const Diagram& d);

    void onScroll(wxScrollEvent& event);
    void onSetFocus(wxFocusEvent& event);
    void onKillFocus(wxFocusEvent& event);
    void onCaretTimer(wxTimerEvent& event);

    struct Seg {
        std::size_t start;  // doc byte offset
        std::size_t length;
        enum class Kind { Text, Code } kind = Kind::Text;
    };
    // Non-text segments on a line (currently inline code); byte ranges.
    std::vector<Seg> inlineCodeSegments(std::size_t line) const;

    void drawTextRun(wxDC& dc, std::string_view utf8, int y, int x,
                     const wxFont& font, const wxColour& colour);
    void drawBlockDecorations(wxDC& dc, std::size_t line, int acc);
    void drawFindUnderlines(wxDC& dc);
    void drawSpanColors(wxDC& dc, std::string_view seg,
                        const LineMetrics& lm, LineStyle style, int vy,
                        std::size_t segLocalBegin, std::size_t segLocalEnd,
                        bool revealMarkers) const;
    void drawLinkUnderlines(wxDC& dc);

    TextBuffer m_buffer;
    ThemeTokens m_theme;
    std::unique_ptr<WxMeasurer> m_measurer;
    std::vector<LineMetrics> m_lines;
    std::vector<char> m_fenced;  // 0 normal, 1 inside, 2 fence marker line
    std::vector<std::uint64_t> m_lineHashes;  // per-line text hash, last layout
    std::vector<unsigned char> m_lineStyles;  // LineStyle at last layout

    std::size_t m_caret = 0;
    std::size_t m_selAnchor = static_cast<std::size_t>(-1);  // none
    int m_scrollY = 0;
    bool m_caretVisible = true;
    bool m_modified = false;
    std::uint64_t m_savedRevision = 0;
    bool m_dragging = false;
    bool m_hoverLink = false;
    bool m_sourceMode = false;
    bool m_hadBom = false;
    const treemk::core::predict::WordPredictor* m_predictor = nullptr;
    bool m_predictEnabled = true;
    std::string m_ghost;  // completion shown after caret
    void updatePrediction();
    void clearPrediction() {
        if (!m_ghost.empty()) {
            m_ghost.clear();
            Refresh();
        }
    }
    bool m_autoIndent = true;
    bool m_linkUnderlines = true;
    struct TaskBox {
        std::size_t x = 0;  // pixel box start (doc coords, no scroll)
        int size = 0;
        char state = ' ';
    };
    TaskBox taskBoxAt(std::size_t line) const;  // invalid if not a task
    bool m_autoClose = true;
    wxString m_path;

    std::vector<std::pair<std::size_t, std::size_t>> m_matches;
    wxString m_query;  // last setQuery pattern (for replace)

    wxScrollBar* m_scrollBar = nullptr;
    wxTimer m_caretTimer;
    wxTimer m_imagePollTimer;

    struct ImageEntry {
        wxBitmap bitmap;
        bool loading = false;
        bool failed = false;
    };
    std::vector<RenderedTable> m_tables;
    std::vector<Diagram> m_diagrams;
    int m_diagPollTick = 0;
    std::string m_cacheRoot;   // <configdir>/prerender
    std::string m_toolDir;     // prerender tool dir ("" = unavailable)
    std::unordered_map<std::string, ImageEntry> m_images;
    std::unordered_set<std::string> m_pendingImages;
    std::shared_ptr<std::atomic<bool>> m_alive;
    std::shared_ptr<ImageBag> m_imageBag;
    void drawTableLine(wxDC& dc, const LineMetrics& lm, int acc);
    void drawDiagramLine(wxDC& dc, const LineMetrics& lm, int acc,
                         int availWidth);
    void drawImageLine(wxDC& dc, const LineMetrics& lm, int acc,
                       int availWidth);
    static bool isWordChar(char c);
    static bool isUtf8Continuation(unsigned char c);
    static constexpr std::size_t kNoSel = static_cast<std::size_t>(-1);
};

}  // namespace treemk::ui
