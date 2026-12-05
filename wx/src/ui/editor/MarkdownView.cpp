#include "ui/editor/MarkdownView.hpp"

#include <wx/clipbrd.h>
#include <wx/dcmemory.h>
#include <wx/dcbuffer.h>
#include <wx/dnd.h>
#include <wx/imagbmp.h>
#include <wx/imagpng.h>
#include <wx/imagjpeg.h>
#include <wx/imagtiff.h>
#include <wx/imagtga.h>
#include <wx/imagxpm.h>
#include <wx/imagiff.h>
#include <wx/dir.h>
#include <wx/filename.h>
#include <wx/msgdlg.h>
#include <wx/utils.h>

#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#include <thread>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>

#include "treemk/fileutils.hpp"
#include "treemk/images.hpp"
#include "treemk/markdown.hpp"
#include "treemk/regex.hpp"
#include "treemk/slug.hpp"
#include "treemk/prerender.hpp"

namespace treemk::ui {
namespace {

constexpr int kMarginX = 10;
constexpr int kScrollBarWidth = 15;

bool utf8Cont(unsigned char c) {
    return (c & 0xC0) == 0x80;
}

std::string lowerAscii(std::string x) {
    for (char& c : x) {
        if (static_cast<unsigned char>(c) < 0x80) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
    }
    return x;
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

    // Pixel advance of a raw UTF-8 byte range (Text style) for the
    // tables-core CellMeasurer seam (S8b cell wrap).
    int textWidthPx(const char* d, std::size_t n) const {
        return textWidth(std::string_view(d, n), LineStyle::Text);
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
wxDEFINE_EVENT(TREEMK_EVT_IMAGE_READY, wxCommandEvent);

class ViewDropTarget : public wxFileDropTarget {
public:
    explicit ViewDropTarget(MarkdownView* view) : m_view(view) {}
    bool OnDropFiles(wxCoord x, wxCoord y,
                     const wxArrayString& filenames) override {
        std::vector<wxString> paths;
        paths.reserve(filenames.size());
        for (const wxString& f : filenames) {
            paths.push_back(f);
        }
        m_view->dropFiles(paths);
        return true;
    }

private:
    MarkdownView* m_view;
};
MarkdownView::MarkdownView(wxWindow* parent, const ThemeTokens& theme)
    : wxControl(parent, wxID_ANY, wxDefaultPosition, {400, 300},
                wxWANTS_CHARS),
      m_theme(theme) {
    m_alive = std::make_shared<std::atomic<bool>>(true);
    SetDropTarget(new ViewDropTarget(this));
    m_imageBag = std::make_shared<ImageBag>();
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
    m_imagePollTimer.SetOwner(this, 3);
    Bind(wxEVT_TIMER, &MarkdownView::pollImages, this, 3);

    m_buffer.setText("");
    relayout();
}

MarkdownView::~MarkdownView() {
    m_alive->store(false);
    if (m_imagePollTimer.IsRunning()) {
        m_imagePollTimer.Stop();
    }
}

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

// Detect image blocks and GFM tables. Uses per-line core helpers; block
// accumulation lives here so no O(document) re-scan happens (line starts are
// already known through the buffer).
namespace {
// Run argv to completion from a worker thread WITHOUT the wx event loop
// (wxExecute SYNC is main-thread-only). Returns exit code, or -1 on spawn
// failure. stdout/stderr redirected to devnull.
int runAndWait(const std::vector<std::string>& argv) {
    std::vector<char*> cargv;
    cargv.reserve(argv.size() + 1);
    for (const std::string& a : argv) {
        cargv.push_back(const_cast<char*>(a.c_str()));
    }
    cargv.push_back(nullptr);
    pid_t pid = fork();
    if (pid < 0) {
        return -1;
    }
    if (pid == 0) {
        int devnull = ::open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            dup2(devnull, STDOUT_FILENO);
            dup2(devnull, STDERR_FILENO);
            close(devnull);
        }
        execvp(cargv[0], cargv.data());
        _exit(127);
    }
    int status = 0;
    if (waitpid(pid, &status, 0) < 0) {
        return -1;
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}
}  // namespace

void MarkdownView::setPrerenderPaths(const wxString& cacheRoot,
                                     const wxString& toolDir) {
    m_cacheRoot = cacheRoot.ToUTF8().data();
    m_toolDir = toolDir.ToUTF8().data();
    relayout();
    Refresh();
}

// Multi-line $$ display math and ```mermaid fences render as one image.
// Inline $...$ keeps styled source (per-span inline raster is a later
// refinement; the plan's degradation path allows raw until ready).
void MarkdownView::detectDiagrams() {
    if (m_toolDir.empty() || m_cacheRoot.empty()) {
        return;  // no node/cache -> leave formulas as source text
    }
    const std::string version = "mj3.2.2/mm11.12";
    const std::size_t n = m_buffer.lineCount();
    for (std::size_t i = 0; i < n && i < m_lines.size(); ++i) {
        if (i < m_fenced.size() && m_fenced[i] == 2) {
            // ```mermaid ... ```
            std::string_view meta = m_buffer.lineText(i);
            const std::size_t tick = meta.find("```");
            std::string lang =
                tick == std::string_view::npos
                    ? std::string()
                    : std::string(core::trim(meta.substr(tick + 3)));
            if (lang != "mermaid") {
                continue;  // other fences stay code blocks (normal handling)
            }
            std::size_t close = n;
            std::string body;
            for (std::size_t j = i + 1; j < n; ++j) {
                std::string_view l = m_buffer.lineText(j);
                if (l.find("```") != std::string_view::npos) {
                    close = j;
                    break;
                }
                body += std::string(l);
                body += "\n";
            }
            if (close == n || core::trim(body).empty()) {
                continue;  // unterminated: show raw
            }
            Diagram d;
            d.kind = core::prerender::Kind::Mermaid;
            d.source = core::trim(body);
            d.display = true;
            d.startLine = i;
            d.endLine = close;
            d.key = core::prerender::cacheKey(d.kind, d.source, d.display,
                                              version);
            const int idx = static_cast<int>(m_diagrams.size());
            m_diagrams.push_back(std::move(d));
            m_lines[i].diagram = idx;
            for (std::size_t j = i + 1; j <= close && j < m_lines.size();
                 ++j) {
                m_lines[j].diagram = -2;  // hidden continuation
            }
            i = close;
            continue;
        }

        std::string_view text = m_buffer.lineText(i);
        if (i < m_fenced.size() && m_fenced[i] == 1) {
            continue;  // inside a non-mermaid fence
        }
        const std::string lt = core::trim(text);
        if (lt.rfind("$$", 0) == 0) {
        }
        if (lt.rfind("$$", 0) != 0) {
            continue;
        }
        // single-line $$...$$ or an opening block
        std::string body;
        std::size_t close = i;
        const std::size_t innerEnd = lt.rfind("$$");
        if (lt.size() > 4 && innerEnd != std::string::npos &&
            innerEnd >= 2) {
            body = lt.substr(2, innerEnd - 2);  // one-line display math
        } else {
            body = lt.substr(2);
            for (std::size_t j = i + 1; j < n; ++j) {
                const std::string l = core::trim(m_buffer.lineText(j));
                if (l == "$$" ||
                    (l.size() >= 2 && l.rfind("$$") != std::string::npos &&
                     l != lt)) {
                    if (l == "$$") {
                        close = j;
                    } else {
                        const std::size_t e = l.rfind("$$");
                        body += l.substr(0, e);
                        close = j;
                    }
                    break;
                }
                body += l;
                body += "\n";
                close = j;
            }
            if (close == i) {
                continue;  // unterminated
            }
        }
        if (core::trim(body).empty()) {
            continue;
        }
        Diagram d;
        d.kind = core::prerender::Kind::Tex;
        d.source = core::trim(body);
        d.display = true;
        d.startLine = i;
        d.endLine = close;
        d.key = core::prerender::cacheKey(d.kind, d.source, d.display,
                                          version);
        const int idx = static_cast<int>(m_diagrams.size());
        m_diagrams.push_back(std::move(d));
        m_lines[i].diagram = idx;
        for (std::size_t j = i + 1; j <= close && j < m_lines.size(); ++j) {
            m_lines[j].diagram = -2;
        }
        i = close;
    }
}

void MarkdownView::requestPrerender(const Diagram& d) {
    if (m_toolDir.empty() || m_cacheRoot.empty()) {
        return;
    }
    const std::string png = core::prerender::rasterPath(m_cacheRoot, d.key);
    auto it = m_images.find(png);
    if (it != m_images.end() &&
        (it->second.bitmap.IsOk() || it->second.loading ||
         it->second.failed)) {
        return;  // cached raster, in flight, or previously failed
    }
    if (core::prerender::ready(m_cacheRoot, d.key)) {
        requestImageLoad(wxString::FromUTF8(png));  // file exists: load it
        return;
    }
    if (core::prerender::readPendingMarker(m_cacheRoot, d.key)) {
        return;  // a worker already owns this key right now
    }
    core::prerender::markPending(m_cacheRoot, d.key);
    m_images[png].loading = true;
    m_pendingImages.insert(png);  // pollImages drains the shared bag
    if (!m_imagePollTimer.IsRunning()) {
        m_imagePollTimer.Start(120);
    }
    std::string toolDir = m_toolDir;
    std::string cacheRoot = m_cacheRoot;
    std::string key = d.key;
    std::string source = d.source;
    std::string svg = core::prerender::svgPath(cacheRoot, key);
    std::string raster = png;
    bool display = d.display;
    bool mermaid = d.kind == core::prerender::Kind::Mermaid;
    std::shared_ptr<std::atomic<bool>> alive = m_alive;
    std::shared_ptr<ImageBag> bag = m_imageBag;
    std::thread([toolDir, cacheRoot, key, source, svg, raster, display,
                 mermaid, alive, bag]() {
        // 1) node worker -> SVG file
        wxString script =
            wxString::FromUTF8((toolDir + (mermaid ? "/mermaid2svg.mjs"
                                                   : "/tex2svg.mjs")));
        std::vector<wxString> argv;
        argv.push_back("node");
        argv.push_back(script);
        if (!mermaid && display) {
            argv.push_back("--display");
        }
        argv.push_back("--out");
        argv.push_back(wxString::FromUTF8(svg));
        // pass source as a single argv element to avoid shell quoting
        argv.push_back(wxString::FromUTF8(source));
        std::vector<std::string> cargv;
        for (const wxString& a : argv) {
            cargv.push_back(a.ToUTF8().data());
        }
        auto failNow = [&]() {
            if (alive->load()) {
                core::prerender::markFail(cacheRoot, key);
                std::lock_guard<std::mutex> lock(bag->mu);
                bag->failed.push_back(raster);
            }
        };
        int rc = runAndWait(cargv);
        if (rc != 0 || !wxFileName(svg).FileExists()) {
            failNow();
            return;
        }
        // 2) rasterize SVG -> PNG (RSVG-backed ImageMagick; transparent bg)
        std::vector<wxString> magick;
        magick.push_back("magick");
        magick.push_back("-density");
        magick.push_back("192");
        magick.push_back("-background");
        magick.push_back("none");
        magick.push_back("-fill");
        magick.push_back("black");
        magick.push_back(wxString::FromUTF8(svg));
        magick.push_back(wxString::FromUTF8(raster));
        std::vector<std::string> margv;
        for (const wxString& a : magick) {
            margv.push_back(a.ToUTF8().data());
        }
        int prc = runAndWait(margv);
        if (prc != 0 || !wxFileName(raster).FileExists()) {
            failNow();
            return;
        }
        auto img = std::make_shared<wxImage>();
        if (!img->LoadFile(wxString::FromUTF8(raster))) {
            if (alive->load()) {
                core::prerender::markFail(cacheRoot, key);
            }
            return;
        }
        core::prerender::markOk(cacheRoot, key);
        std::lock_guard<std::mutex> lock(bag->mu);
        bag->done.emplace_back(raster, img);
    }).detach();
}

void MarkdownView::drawDiagramLine(wxDC& dc, const LineMetrics& lm, int acc,
                                   int availWidth) {
    if (lm.diagram < 0 ||
        lm.diagram >= static_cast<int>(m_diagrams.size())) {
        return;  // hidden continuation or stale index
    }
    const Diagram& d = m_diagrams[lm.diagram];
    const std::string png = core::prerender::rasterPath(m_cacheRoot, d.key);
    auto it = m_images.find(png);
    if (it != m_images.end() && it->second.bitmap.IsOk()) {
        const wxSize nat = it->second.bitmap.GetSize();
        const int w = std::min(nat.GetWidth() / 2, availWidth);  // 2x source
        const int h = std::max(
            12, static_cast<int>(static_cast<double>(nat.GetHeight()) *
                                 w / std::max(1, nat.GetWidth() / 2)));
        if (w * 2 == nat.GetWidth()) {
            dc.DrawBitmap(it->second.bitmap, kMarginX, acc + 2, true);
        } else {
            wxImage scaled =
                it->second.bitmap.ConvertToImage().Scale(w, h,
                                                         wxIMAGE_QUALITY_HIGH);
            dc.DrawBitmap(wxBitmap(scaled), kMarginX, acc + 2, true);
        }
        return;
    }
    if (it != m_images.end() && it->second.failed) {
        // keep raw source visible on failure: caller already skipped text
        // paint for this line, so re-draw the source line dimmed.
        dc.SetTextForeground(m_theme.secondary);
        dc.SetFont(m_measurer->font(LineStyle::Text));
        dc.DrawText(
            wxString::FromUTF8(d.source.data(), d.source.size()), kMarginX,
            acc + 2);
        return;
    }
    // pending: dim source line (raw until ready)
    dc.SetTextForeground(m_theme.secondary);
    dc.SetFont(m_measurer->font(LineStyle::Text));
    const std::string_view line = m_buffer.lineText(d.startLine);
    dc.DrawText(wxString::FromUTF8(line.data(), line.size()), kMarginX,
                acc + 2);
}

void MarkdownView::detectBlocks() {
    m_tables.clear();
    for (std::size_t i = 0; i < m_lines.size(); ++i) {
        if (m_lines[i].table >= 0) {
            // S8b: a line flagged as a table row in the previous pass got a
            // fragment-derived height. If it is no longer part of a table
            // (header/delimiter edited away) after this re-detect, restore
            // its natural wrapped height. Images/diagrams (table==-1) are
            // left for reserveBlockHeights().
            m_lines[i].height = std::max(
                1, static_cast<int>(m_lines[i].visual.size()) *
                       m_measurer->lineHeight(styleForLine(i)));
        }
        m_lines[i].table = -1;
        m_lines[i].tableRow = -1;
        m_lines[i].imageLine = false;
        m_lines[i].imagePath.Clear();
        m_lines[i].diagram = -1;
    }
    m_diagrams.clear();
    const std::size_t n = m_buffer.lineCount();
    for (std::size_t i = 0; i < n && i < m_lines.size(); ++i) {
        const std::size_t fenceIdx = i < m_fenced.size() ? m_fenced[i] : 0;
        if (fenceIdx) {
            continue;  // inside/around code
        }
        const std::string_view text = m_buffer.lineText(i);
        if (const char* bang = strchr(text.data(), '!');
            bang && static_cast<std::size_t>(bang - text.data()) <
                        text.size()) {
            auto img = core::parseImageBlock(text);
            if (img.valid) {
                m_lines[i].imageLine = true;
                if (auto resolved = core::resolveImagePath(
                        img.pathRaw, m_path.ToUTF8().data())) {
                    m_lines[i].imagePath =
                        wxString::FromUTF8(*resolved);
                }
                continue;
            }
        }
        if (i + 1 >= n || text.find('|') == std::string_view::npos) {
            continue;
        }
        const std::string_view next = m_buffer.lineText(i + 1);
        if (!core::looksLikeRow(text) ||
            !core::isTableDelimiterLine(next)) {
            continue;
        }
        core::TableBlock tb;
        tb.startLine = i;
        tb.aligns = core::tableAlignments(next);
        tb.columns = tb.aligns.size();
        auto addRow = [&](std::size_t lineIdx, bool header, bool delim) {
            core::TableRow r;
            r.line = lineIdx;
            r.cells = core::tableCells(m_buffer.lineText(lineIdx));
            r.header = header;
            r.delimiter = delim;
            tb.rows.push_back(std::move(r));
            tb.endLine = lineIdx;
        };
        addRow(i, true, false);
        addRow(i + 1, false, true);
        std::size_t j = i + 2;
        for (; j < n; ++j) {
            const std::string_view line = m_buffer.lineText(j);
            if (!core::looksLikeRow(line) || core::trim(line).empty() ||
                core::isTableDelimiterLine(line)) {
                break;
            }
            addRow(j, false, false);
        }
        RenderedTable rt;
        rt.block = std::move(tb);
        const int tableIdx = static_cast<int>(m_tables.size());
        m_tables.push_back(std::move(rt));
        computeTableGeometry(m_tables.back());
        for (std::size_t r = 0; r < m_tables[tableIdx].block.rows.size();
             ++r) {
            const std::size_t lineIdx =
                m_tables[tableIdx].block.rows[r].line;
            if (lineIdx < m_lines.size()) {
                m_lines[lineIdx].table = tableIdx;
                m_lines[lineIdx].tableRow = static_cast<int>(r);
                if (!m_sourceMode) {
                    // Cell wrap may make rows taller than one text line
                    // (S8b). Source mode keeps the raw-line height.
                    m_lines[lineIdx].height = std::max(
                        1, m_tables[tableIdx].rows[r].height);
                }
            }
        }
        i = j - 1;  // continue after block
    }
}

namespace {
// tableCells() already resolved \| -> | into cell.text (span still holds
// raw bytes). Rebuild a ResolvedCell (cp -> bytes-within-span) from the
// raw span so fragment cpStart maps back to SOURCE bytes if ever needed;
// wrapping itself only needs resolved text + a resolved byte map, which
// resolveTableCell on the RAW span would give — but we do not have the
// raw line here. Resolving from the resolved text is byte-identical for
// non-escape content and escape-free after resolution, which is all wrap
// needs (caret maps cp -> resolved byte -> span via tableCells' map,
// rebuilt here with resolveTableCell against cell.text).
core::ResolvedCell resolveFromSpan(const core::TableCell& cell) {
    return core::resolveTableCell(cell.text);
}
}  // namespace

void MarkdownView::computeTableGeometry(RenderedTable& t) const {
    constexpr int kPad = 10;
    t.x0 = kMarginX;
    const std::size_t cols = t.block.columns;
    t.cols.assign(cols, {});
    if (!m_measurer || cols == 0) {
        return;
    }
    const wxSize client = GetClientSize();
    const int maxWidth =
        std::max(200, client.x - 2 * kMarginX - kScrollBarWidth);
    for (std::size_t c = 0; c < cols; ++c) {
        int w = 0;
        for (const auto& row : t.block.rows) {
            if (row.delimiter || c >= row.cells.size()) {
                continue;
            }
            w = std::max(
                w, m_measurer->textWidth(row.cells[c].text,
                                         LineStyle::Text));
        }
        t.cols[c].width = w + 2 * kPad;
    }
    int total = 0;
    for (const TableColumn& c : t.cols) {
        total += c.width;
    }
    if (total > maxWidth) {
        // Wide tables: shrink columns towards the 60px floor; cell text
        // then wraps inside the column (S8b) instead of clipping.
        const double scale = static_cast<double>(maxWidth) / total;
        total = 0;
        for (TableColumn& c : t.cols) {
            c.width = std::max(60, static_cast<int>(c.width * scale));
            total += c.width;
        }
    }
    t.totalWidth = total;

    // Wrap each cell into column-width fragments and derive row heights.
    const int lh = m_measurer->lineHeight(LineStyle::Text);
    const int kCellPadY = 2;
    t.rows.clear();
    for (const auto& row : t.block.rows) {
        RowRender rr;
        rr.byCol.resize(t.cols.size());
        rr.height = std::max(lh + 4, 2 * kCellPadY + lh);
        if (row.delimiter) {
            t.rows.push_back(std::move(rr));
            continue;
        }
        for (std::size_t c = 0; c < row.cells.size() &&
                                c < t.cols.size(); ++c) {
            const std::size_t spanW = row.cells[c].length;
            if (spanW == 0) {
                continue;
            }
            // Caret mapping works in RESOLVED-text coordinates: fragments
            // carry cp ranges over cell.text, and tableXForPos maps
            // span bytes -> resolved cps with the same resolver seam.
            core::CellMeasurer cm;
            const WxMeasurer* me = m_measurer.get();
            cm.ctx = me;
            cm.advance = [](const void* ctx, const char* d, std::size_t n) {
                return static_cast<const WxMeasurer*>(ctx)->textWidthPx(d, n);
            };
            // v1 draws text inset 5px per side; wrap to the same content box.
            rr.byCol[c] = core::wrapResolvedCell(
                resolveFromSpan(row.cells[c]), cm,
                static_cast<std::size_t>(std::max(8, t.cols[c].width - 10)));
            const std::size_t n = rr.byCol[c].size();
            if (n > 1 || (n == 1 && !rr.byCol[c].front().text.empty())) {
                rr.height = std::max(
                    rr.height, 2 * kCellPadY + lh * static_cast<int>(n));
            }
        }
        t.rows.push_back(std::move(rr));
    }
}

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
        // Block membership depends on neighbor lines: re-detect when any
        // changed line (or its neighbors) touches table/image syntax.
        bool blocksMayChange = false;
        for (std::size_t i : changed) {
            for (std::size_t k = i > 0 ? i - 1 : 0;
                 k <= i + 1 && k < m_buffer.lineCount(); ++k) {
                const std::string_view t = m_buffer.lineText(k);
                if (t.find('|') != std::string_view::npos ||
                    t.find("!(") != std::string_view::npos ||
                    t.find('$') != std::string_view::npos ||
                    t.find("mermaid") != std::string_view::npos) {
                    blocksMayChange = true;
                }
            }
        }
        if (blocksMayChange) {
            detectBlocks();
            detectDiagrams();
        }
        for (std::size_t i = 0; i < m_lines.size(); ++i) {
            if (m_lines[i].imageLine && !m_lines[i].imagePath.empty()) {
                requestImageLoad(m_lines[i].imagePath);
            }
        }
        for (std::size_t i = 0; i < m_lines.size(); ++i) {
            if (m_lines[i].diagram >= 0 &&
                m_lines[i].diagram <
                    static_cast<int>(m_diagrams.size())) {
                requestPrerender(m_diagrams[m_lines[i].diagram]);
            }
        }
        reserveBlockHeights();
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
    detectBlocks();
    detectDiagrams();
    for (std::size_t i = 0; i < m_lines.size(); ++i) {
        if (m_lines[i].imageLine && !m_lines[i].imagePath.empty()) {
            requestImageLoad(m_lines[i].imagePath);
        }
        if (m_lines[i].diagram >= 0 &&
            m_lines[i].diagram < static_cast<int>(m_diagrams.size())) {
            requestPrerender(m_diagrams[m_lines[i].diagram]);
        }
    }
    reserveBlockHeights();
    m_lineHashes = std::move(newHashes);
}

void MarkdownView::reserveBlockHeights() {
    // Image lines: reserve display height (loaded bitmap or placeholder).
    for (std::size_t i = 0; i < m_lines.size(); ++i) {
        if (m_lines[i].imageLine && !m_sourceMode) {
            const wxSize client = GetClientSize();
            const int avail =
                std::max(80, client.x - 2 * kMarginX - kScrollBarWidth);
            const int h = imageDisplayHeight(m_lines[i].imagePath, avail);
            if (h > 0) {
                m_lines[i].height = h + 6;
            }
        }
        if (m_lines[i].diagram >= 0 &&
            m_lines[i].diagram < static_cast<int>(m_diagrams.size()) &&
            !m_sourceMode) {
            const Diagram& d = m_diagrams[m_lines[i].diagram];
            const std::string png =
                core::prerender::rasterPath(m_cacheRoot, d.key);
            auto it = m_images.find(png);
            const int avail =
                std::max(80, GetClientSize().x - 2 * kMarginX -
                                 kScrollBarWidth);
            int h = 40;  // pending/fallback: one dimmed source line-ish
            if (it != m_images.end() && it->second.bitmap.IsOk()) {
                const wxSize nat = it->second.bitmap.GetSize();
                const int w = std::min(nat.GetWidth() / 2, avail);
                h = std::max(
                    24, static_cast<int>(static_cast<double>(
                            nat.GetHeight()) *
                        w / std::max(1, nat.GetWidth() / 2)));
            }
            m_lines[i].height = h + 6;
        }
    }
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
            if (lm.table >= 0 && !m_sourceMode) {
                return tablePosForX(lm, i, pt.x, std::max(0, y - acc));
            }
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
    if (line < m_lines.size() && m_lines[line].table >= 0 &&
        !m_sourceMode) {
        x = tableXForPos(m_lines[line], line, m_caret);
        return {x, y + tableYForPos(m_lines[line], line, m_caret)};
    }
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
            if (lm.table >= 0 && !m_sourceMode) {
                // S8b: vertical moves into a wrapped table row use the
                // same fragment hit-test as mouse clicks.
                setCaret(tablePosForX(lm, i, x, local), extend);
                return;
            }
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
    updatePrediction();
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

void MarkdownView::insertAtCaret(const wxString& text) {
    insertAtCaret(std::string(text.ToUTF8().data(), text.ToUTF8().length()));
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

void MarkdownView::updatePrediction() {
    m_ghost.clear();
    if (!m_predictor || !m_predictEnabled || hasSelection() ||
        m_buffer.size() == 0) {
        return;
    }
    const std::size_t line = m_buffer.lineOfPos(m_caret);
    const std::size_t ls = m_buffer.lineStart(line);
    const std::size_t le = m_buffer.lineEnd(line);
    if (m_caret > le) {
        return;
    }
    // Only complete when the caret sits at a word end and the char after is
    // whitespace/EOL (reference parity: no mid-word ghost).
    const char after = static_cast<char>(m_buffer.charAt(m_caret));
    if (m_caret < le && after != ' ' && after != '\t') {
        return;
    }
    std::string_view text = m_buffer.lineText(line);
    std::size_t rel = m_caret - ls;
    std::size_t b = rel;
    while (b > 0 && isWordChar(static_cast<char>(text[b - 1]))) {
        --b;
    }
    if (b == rel) {
        return;  // caret not after a word
    }
    const std::string current(text.substr(b, rel - b));
    // previous word
    std::size_t pb = b;
    while (pb > 0 && (text[pb - 1] == ' ' || text[pb - 1] == '\t')) {
        --pb;
    }
    std::size_t pwEnd = pb;
    while (pb > 0 && isWordChar(static_cast<char>(text[pb - 1]))) {
        --pb;
    }
    const std::string prev(text.substr(pb, pwEnd - pb));

    const std::string sugg = m_predictor->predict(current, prev);
    if (sugg.size() > current.size() &&
        lowerAscii(sugg.substr(0, current.size())) ==
            lowerAscii(current)) {
        m_ghost = sugg.substr(current.size());
    }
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
    switch (code) {
        case WXK_LEFT:
        case WXK_RIGHT:
        case WXK_HOME:
        case WXK_END:
        case WXK_ESCAPE:
            if (!m_ghost.empty()) {
                m_ghost.clear();
                Refresh();
            }
            break;
        default:
            break;
    }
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
            case 'C':
                doCopy(false);
                return;
            case 'X':
                doCopy(true);
                return;
            case 'V': {
                bool hasBitmap = false;
                if (wxTheClipboard->Open()) {
                    hasBitmap = wxTheClipboard->IsSupported(wxDF_BITMAP);
                    wxTheClipboard->Close();
                }
                if (hasBitmap) {
                    pasteImage();
                } else {
                    doPaste();
                }
                return;
            }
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
            if (!shift && !m_ghost.empty()) {
                const std::string g = m_ghost;
                m_ghost.clear();
                insertAtCaret(g);
                return;
            }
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
    if (!m_sourceMode) {
        const std::size_t line = m_buffer.lineOfPos(m_caret);
        if (line < m_lines.size() && m_lines[line].imageLine &&
            !m_lines[line].imagePath.empty()) {
            const int yTop = lineYOffset(line) - m_scrollY;
            const wxPoint p = event.GetPosition();
            if (p.y >= yTop && p.y <= yTop + m_lines[line].height &&
                p.x >= kMarginX) {
                wxLaunchDefaultApplication(m_lines[line].imagePath);
                return;
            }
        }
    }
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
    const int w = std::max(0, size.x);
    const int h = std::max(1, size.y);
    m_scrollBar->SetSize(std::max(0, w - kScrollBarWidth), 0, kScrollBarWidth,
                         h);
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
            if (lm.table >= 0 && !m_sourceMode) {
                drawTableLine(dc, lm, acc);
                acc += lm.height;
                continue;
            }
            if (lm.imageLine && !m_sourceMode) {
                drawImageLine(dc, lm, acc,
                              GetClientSize().x - 2 * kMarginX -
                                  kScrollBarWidth);
                acc += lm.height;
                continue;
            }
            if (lm.diagram >= 0 && !m_sourceMode) {
                drawDiagramLine(dc, lm, acc,
                                GetClientSize().x - 2 * kMarginX -
                                    kScrollBarWidth);
                acc += lm.height;
                continue;
            }
            if (lm.diagram == -2 && !m_sourceMode) {
                // Hidden continuation of a $$ / mermaid block: show the raw
                // line dimmed so the block stays editable and visually
                // coherent under the rendered raster.
                dc.SetTextForeground(m_theme.secondary);
                dc.SetFont(m_measurer->font(LineStyle::Text));
                const std::string_view text = m_buffer.lineText(i);
                dc.DrawText(
                    wxString::FromUTF8(text.data(), text.size()), kMarginX,
                    acc);
                acc += lm.height;
                continue;
            }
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

    if (!m_ghost.empty() && HasFocus()) {
        const wxPoint cp = caretPixel();
        dc.SetTextForeground(m_theme.secondary);
        dc.SetFont(m_measurer->font(LineStyle::Text));
        dc.DrawText(wxString::FromUTF8(m_ghost.data(), m_ghost.size()),
                    cp.x + 1, cp.y);
    }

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
    m_query = pattern;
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

namespace {
std::size_t cpCount(std::string_view s) {
    std::size_t n = 0;
    for (char c : s) {
        if ((static_cast<unsigned char>(c) & 0xC0) != 0x80) {
            ++n;
        }
    }
    return n;
}
// Byte index just past the n-th codepoint (n may exceed the length).
std::size_t byteAfterCp(std::string_view s, std::size_t n) {
    std::size_t seen = 0;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) {
            if (seen == n) {
                return i;
            }
            ++seen;
        }
    }
    return s.size();
}
}  // namespace

void MarkdownView::breakLines(int columns) {
    if (columns <= 0) {
        return;
    }
    std::size_t b = 0;
    std::size_t e = m_buffer.size();
    if (hasSelection()) {
        auto [sb, se] = selectionRange();
        b = sb;
        e = se;
    }
    const std::string text = m_buffer.substring(b, e - b);
    std::string out;
    std::size_t pos = 0;
    while (pos <= text.size()) {
        std::size_t nl = text.find('\n', pos);
        std::string_view line = text.substr(
            pos, nl == std::string::npos ? std::string::npos : nl - pos);
        while (cpCount(line) > static_cast<std::size_t>(columns)) {
            // last space with codepoint index < columns
            std::size_t cutByte = std::string::npos;
            std::size_t cp = 0;
            for (std::size_t i = 0; i < line.size(); ++i) {
                if ((static_cast<unsigned char>(line[i]) & 0xC0) != 0x80) {
                    if (cp >= static_cast<std::size_t>(columns)) {
                        break;
                    }
                    if (line[i] == ' ') {
                        cutByte = i;
                    }
                    ++cp;
                }
            }
            std::string head;
            std::string rest;
            if (cutByte != std::string::npos) {
                head = std::string(line.substr(0, cutByte));
                std::string_view r = line.substr(cutByte + 1);
                const std::size_t nb = r.find_first_not_of(' ');
                rest = nb == std::string_view::npos
                           ? std::string()
                           : std::string(r.substr(nb));
            } else {
                const std::size_t hb = byteAfterCp(line,
                                                   static_cast<std::size_t>(columns));
                head = std::string(line.substr(0, hb));
                rest = std::string(line.substr(hb));
            }
            out += head;
            out += '\n';
            line = rest;
        }
        out += line;
        if (nl == std::string::npos) {
            break;
        }
        out += '\n';
        pos = nl + 1;
    }
    if (out == text) {
        return;
    }
    m_buffer.replace(b, e - b, out);
    m_caret = b + out.size();
    m_selAnchor = kNoSel;
    noteEdit();
    ensureCaretVisible();
    Refresh();
}

void MarkdownView::joinLines() {
    std::size_t b = 0;
    std::size_t e = m_buffer.size();
    const bool sel = hasSelection();
    if (sel) {
        auto [sb, se] = selectionRange();
        b = sb;
        e = se;
    }
    std::string text = m_buffer.substring(b, e - b);
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\n') {
            const bool prevText =
                i > 0 && text[i - 1] != '\n' && !(sel && i == 0);
            const bool nextText =
                i + 1 < text.size() && text[i + 1] != '\n';
            if (!sel) {
                // whole doc: only single-newline paragraph continuations
                if (prevText && nextText) {
                    out += ' ';
                    continue;
                }
            } else {
                // selection: join everything (Qt replaces all \n with space)
                out += ' ';
                continue;
            }
        }
        out += text[i];
    }
    if (out == text) {
        return;
    }
    m_buffer.replace(b, e - b, out);
    m_caret = b + out.size();
    m_selAnchor = kNoSel;
    noteEdit();
    ensureCaretVisible();
    Refresh();
}

std::size_t MarkdownView::replaceCurrent(const wxString& replacement) {
    if (m_matches.empty()) {
        return 0;
    }
    const std::string rep = toUtf8(replacement);
    const std::size_t from = m_caret;
    // First match at or after the caret (wrap to the front if none).
    std::size_t idx = m_matches.size();
    for (std::size_t i = 0; i < m_matches.size(); ++i) {
        if (m_matches[i].first >= from) {
            idx = i;
            break;
        }
    }
    if (idx == m_matches.size()) {
        idx = 0;
    }
    const auto [b, e] = m_matches[idx];
    m_buffer.replace(b, e - b, rep);
    const std::size_t newCaret = b + rep.size();
    m_selAnchor = kNoSel;
    noteEdit();
    // Recompute matches, then place caret at the next match after the edit.
    setQuery(m_query);
    m_caret = newCaret;
    for (const auto& [mb, me] : m_matches) {
        if (mb >= newCaret) {
            m_caret = mb;
            break;
        }
    }
    relayout();
    ensureCaretVisible();
    Refresh();
    return m_matches.size();
}

std::size_t MarkdownView::replaceAll(const wxString& replacement) {
    if (m_matches.empty()) {
        return 0;
    }
    const std::string rep = toUtf8(replacement);
    m_buffer.beginEdit();  // one undo step for the whole batch
    // Apply back-to-front so earlier byte offsets stay valid.
    for (std::size_t i = m_matches.size(); i-- > 0;) {
        const auto [b, e] = m_matches[i];
        m_buffer.replace(b, e - b, rep);
    }
    m_buffer.endEdit();
    m_selAnchor = kNoSel;
    noteEdit();
    setQuery(m_query);  // refresh highlight for remaining/new matches
    Refresh();
    return m_matches.size();
}

// ---------- images (S4.2) ----------

int MarkdownView::imageDisplayHeight(const wxString& path,
                                     int availWidth) const {
    if (path.empty()) {
        return 120;  // placeholder box height for missing images
    }
    auto it = m_images.find(path.ToUTF8().data());
    if (it == m_images.end() || !it->second.bitmap.IsOk()) {
        return it != m_images.end() && it->second.loading ? 120 : 120;
    }
    const wxSize natural = it->second.bitmap.GetSize();
    const int w = std::min(natural.GetWidth(), availWidth);
    return std::max(24, static_cast<int>(
                           static_cast<double>(natural.GetHeight()) * w /
                           std::max(1, natural.GetWidth())));
}

void MarkdownView::requestImageLoad(const wxString& path) {
    const std::string key = path.ToUTF8().data();
    auto it = m_images.find(key);
    if (it != m_images.end() &&
        (it->second.bitmap.IsOk() || it->second.loading ||
         it->second.failed)) {
        return;
    }
    if (m_pendingImages.count(key)) {
        return;
    }
    m_pendingImages.insert(key);
    if (it == m_images.end()) {
        m_images[key].loading = true;
    } else {
        it->second.loading = true;
    }
    if (m_imagePollTimer.IsRunning() == false) {
        m_imagePollTimer.Start(120);
    }
    std::string pathCopy = key;
    std::shared_ptr<ImageBag> bag = m_imageBag;
    std::shared_ptr<std::atomic<bool>> alive = m_alive;
    std::thread([pathCopy, bag, alive]() {
        auto img = std::make_shared<wxImage>();
        bool ok = img->LoadFile(wxString::FromUTF8(pathCopy));
        std::lock_guard<std::mutex> lock(bag->mu);
        if (ok) {
            bag->done.emplace_back(pathCopy, img);
        } else {
            bag->failed.push_back(pathCopy);
        }
        (void)alive;
    }).detach();
}

void MarkdownView::pollImages(wxTimerEvent&) {
    bool got = false;
    {
        std::lock_guard<std::mutex> lock(m_imageBag->mu);
        for (auto& [key, img] : m_imageBag->done) {
            auto it = m_images.find(key);
            if (it != m_images.end()) {
                it->second.bitmap = wxBitmap(*img);
                it->second.loading = false;
            }
            m_pendingImages.erase(key);
            got = true;
        }
        m_imageBag->done.clear();
        for (const std::string& key : m_imageBag->failed) {
            auto it = m_images.find(key);
            if (it != m_images.end()) {
                it->second.loading = false;
                it->second.failed = true;
            }
            m_pendingImages.erase(key);
            got = true;
        }
        m_imageBag->failed.clear();
    }
    if (got) {
        relayout();  // re-detect/re-reserve if content changed
        // Content hashes may be unchanged (bitmap just arrived): recompute
        // block heights directly so lines grow from placeholder to image.
        reserveBlockHeights();
        clampScroll();
        syncScrollBar();
        Refresh();
    } else if (m_pendingImages.empty()) {
        m_imagePollTimer.Stop();
    }
}

void MarkdownView::drawImageLine(wxDC& dc, const LineMetrics& lm, int acc,
                                 int availWidth) {
    const std::string key = lm.imagePath.ToUTF8().data();
    auto it = m_images.find(key);
    if (lm.imagePath.empty() || (it != m_images.end() && it->second.failed)) {
        // broken image: dashed placeholder + alt
        dc.SetPen(wxPen(m_theme.brokenLink, 1, wxPENSTYLE_SHORT_DASH));
        dc.SetBrush(*wxTRANSPARENT_BRUSH);
        dc.DrawRectangle(kMarginX, acc + 2, std::min(320, availWidth),
                         lm.height - 6);
        dc.SetTextForeground(m_theme.brokenLink);
        dc.SetFont(m_measurer->font(LineStyle::Text));
        auto img = core::parseImageBlock(std::string(m_buffer.lineText(
            m_buffer.lineOfPos(lm.visual.empty() ? 0 : lm.visual[0].start))));
        dc.DrawText("[" + wxString::FromUTF8(img.alt) + "]", kMarginX + 10,
                    acc + 8);
        return;
    }
    if (it != m_images.end() && it->second.bitmap.IsOk()) {
        const wxSize natural = it->second.bitmap.GetSize();
        const int w = std::min(natural.GetWidth(), availWidth);
        if (w == natural.GetWidth()) {
            dc.DrawBitmap(it->second.bitmap, kMarginX, acc + 2, true);
        } else {
            // wxDC has no scaled blit: pre-scale the image once.
            const int h = std::max(
                24, static_cast<int>(static_cast<double>(
                        natural.GetHeight()) *
                    w / std::max(1, natural.GetWidth())));
            wxImage scaled =
                it->second.bitmap.ConvertToImage().Scale(
                    w, h, wxIMAGE_QUALITY_HIGH);
            dc.DrawBitmap(wxBitmap(scaled), kMarginX, acc + 2, true);
        }
        return;
    }
    // loading placeholder
    dc.SetPen(wxPen(m_theme.subtleMarkup, 1, wxPENSTYLE_SHORT_DASH));
    dc.SetBrush(*wxTRANSPARENT_BRUSH);
    dc.DrawRectangle(kMarginX, acc + 2, 200, lm.height - 6);
}

// ---------- tables (S4.3) ----------

void MarkdownView::drawTableLine(wxDC& dc, const LineMetrics& lm, int acc) {
    const RenderedTable& t = m_tables[lm.table];
    const core::TableRow& row = t.block.rows[lm.tableRow];
    static const RowRender kEmpty{};
    const RowRender& rr = lm.tableRow >= 0 &&
                                  lm.tableRow < static_cast<int>(t.rows.size())
                              ? t.rows[lm.tableRow]
                              : kEmpty;
    const int lh = m_measurer->lineHeight(LineStyle::Text);
    const int y = acc;
    const int rowH = lm.height;  // = rows[..].height from geometry
    const wxColour grid = m_theme.border;
    const int x0 = t.x0;

    if (row.header) {
        dc.SetBrush(m_theme.tableHeaderBg);
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.DrawRectangle(x0, y, t.totalWidth, rowH);
    }
    // cell texts (wrapped fragments stacked vertically, S8b)
    int x = x0;
    dc.SetFont(m_measurer->font(LineStyle::Text));
    for (std::size_t c = 0; c < t.cols.size(); ++c) {
        const int cw = t.cols[c].width;
        if (c < row.cells.size()) {
            const core::Align a = c < t.block.aligns.size()
                                      ? t.block.aligns[c]
                                      : core::Align::Left;
            dc.SetTextForeground(row.header ? m_theme.heading : m_theme.text);
            dc.SetClippingRegion(x, y, cw, rowH);
            const std::vector<core::CellFragment>& frags =
                c < rr.byCol.size() ? rr.byCol[c]
                                    : std::vector<core::CellFragment>{};
            if ((frags.empty() || row.delimiter) &&
                !row.cells[c].text.empty()) {
                // Delimiter row (dashes) / unwrapped fallback: source text
                // as-is on the first fragment slot.
                const wxString text =
                    wxString::FromUTF8(row.cells[c].text);
                const int tw = m_measurer->textWidth(row.cells[c].text,
                                                     LineStyle::Text);
                int tx = x + 5;
                if (a == core::Align::Center)
                    tx = x + std::max(5, (cw - tw) / 2);
                else if (a == core::Align::Right)
                    tx = x + std::max(5, cw - tw - 5);
                dc.DrawText(text, tx, y + 2);
            } else {
                for (std::size_t fi = 0; fi < frags.size(); ++fi) {
                    const wxString text =
                        wxString::FromUTF8(frags[fi].text);
                    const int tw = m_measurer->textWidth(
                        frags[fi].text, LineStyle::Text);
                    int tx = x + 5;
                    if (a == core::Align::Center)
                        tx = x + std::max(5, (cw - tw) / 2);
                    else if (a == core::Align::Right)
                        tx = x + std::max(5, cw - tw - 5);
                    dc.DrawText(text, tx, y + 2 + (int)fi * lh);
                }
            }
            dc.DestroyClippingRegion();
        }
        x += cw;
    }
    // grid: vertical separators + header underline
    dc.SetPen(wxPen(grid, 1));
    x = x0;
    for (std::size_t c = 0; c <= t.cols.size(); ++c) {
        if (c < t.cols.size()) {
            dc.DrawLine(x, y, x, y + rowH);
            x += t.cols[c].width;
        } else {
            dc.DrawLine(x, y, x, y + rowH);
        }
    }
    if (row.header) {
        dc.DrawLine(x0, y + rowH - 1, x0 + t.totalWidth, y + rowH - 1);
    }
}

namespace {
// Caret byte -> wrapped fragment index (S8b). `local` is the byte offset
// within the cell's RAW span; fragment cp ranges are over the resolved
// text, so bridge through the same resolver the wrapper used.
std::size_t fragmentForByte(const std::vector<core::CellFragment>& frags,
                            std::string_view span, std::size_t local) {
    const auto rc = core::resolveTableCell(span);
    std::size_t cp = 0;
    for (std::size_t i = 0; i + 1 < rc.cpByte.size(); ++i) {
        if (rc.cpByte[i] <= local) cp = i;
    }
    for (std::size_t f = 0; f < frags.size(); ++f) {
        if (cp < frags[f].cpStart) return f;  // early: clamp to this slot
        if (cp < frags[f].cpStart + frags[f].cpCount) return f;
    }
    return frags.empty() ? 0 : frags.size() - 1;
}
}  // namespace

int MarkdownView::tableYForPos(const LineMetrics& lm, std::size_t line,
                               std::size_t byte) const {
    (void)line;
    if (lm.table < 0 || lm.table >= static_cast<int>(m_tables.size())) {
        return 0;
    }
    const RenderedTable& t = m_tables[lm.table];
    if (lm.tableRow < 0 ||
        lm.tableRow >= static_cast<int>(t.block.rows.size()) ||
        lm.tableRow >= static_cast<int>(t.rows.size())) {
        return 0;
    }
    const core::TableRow& row = t.block.rows[lm.tableRow];
    const RowRender& rr = t.rows[lm.tableRow];
    const std::size_t lh = m_measurer->lineHeight(LineStyle::Text);
    const std::size_t lineBase = m_buffer.lineStart(line);
    const std::size_t local = byte > lineBase ? byte - lineBase : 0;
    const std::string_view lineText = m_buffer.lineText(line);
    for (std::size_t c = 0; c < row.cells.size() && c < rr.byCol.size();
         ++c) {
        const core::TableCell& cell = row.cells[c];
        if (local <= cell.start + cell.length) {
            const std::size_t f = fragmentForByte(
                rr.byCol[c], lineText.substr(cell.start, cell.length),
                local > cell.start ? local - cell.start : 0);
            return 2 + static_cast<int>(f * lh);
        }
    }
    return 2;  // before first cell: outer pipe bytes etc.
}

int MarkdownView::tableXForPos(const LineMetrics& lm, std::size_t line,
                               std::size_t byte) const {
    if (lm.table < 0 || lm.table >= static_cast<int>(m_tables.size())) {
        return kMarginX;
    }
    const RenderedTable& t = m_tables[lm.table];
    if (lm.tableRow < 0 ||
        lm.tableRow >= static_cast<int>(t.block.rows.size())) {
        return kMarginX;
    }
    const core::TableRow& row = t.block.rows[lm.tableRow];
    // Empty rows: geometry was skipped (no measurer); no wrap info exists,
    // behave like v1 single-line cells.
    static const RowRender kEmpty{};
    const RowRender& rr =
        lm.tableRow >= 0 && lm.tableRow < static_cast<int>(t.rows.size())
            ? t.rows[lm.tableRow]
            : kEmpty;
    const std::size_t lineBase = m_buffer.lineStart(line);
    const std::size_t local = byte > lineBase ? byte - lineBase : 0;
    const std::string_view lineText = m_buffer.lineText(line);
    int x = t.x0;
    for (std::size_t c = 0; c < t.cols.size(); ++c) {
        if (c < row.cells.size()) {
            const core::TableCell& cell = row.cells[c];
            if (local <= cell.start + cell.length) {
                std::string_view span =
                    lineText.substr(cell.start, cell.length);
                const std::size_t inCell =
                    local > cell.start ? local - cell.start : 0;
                const auto rc = core::resolveTableCell(span);
                std::size_t cp = 0;
                for (std::size_t i = 0; i + 1 < rc.cpByte.size(); ++i) {
                    if (rc.cpByte[i] <= inCell) {
                        cp = i;
                    }
                }
                const std::vector<core::CellFragment>& frags =
                    c < rr.byCol.size() ? rr.byCol[c]
                                        : std::vector<core::CellFragment>{};
                const std::size_t f =
                    fragmentForByte(frags, span,
                                    local > cell.start ? local - cell.start
                                                       : 0);
                std::string_view useText = span;
                std::size_t useCp = cp;
                if (f < frags.size()) {
                    useText = frags[f].text;
                    useCp = cp >= frags[f].cpStart
                                ? std::min(cp - frags[f].cpStart,
                                           frags[f].cpCount)
                                : 0;
                }
                const int inside =
                    m_measurer->xOfCodepoint(useText, useCp,
                                             LineStyle::Text);
                return x + 5 + inside;
            }
        }
        x += t.cols[c].width;
    }
    return t.x0 + t.totalWidth;
}

std::size_t MarkdownView::tablePosForX(const LineMetrics& lm,
                                       std::size_t line, int px,
                                       int yInLine) const {
    if (lm.table < 0 || lm.table >= static_cast<int>(m_tables.size())) {
        return m_buffer.lineStart(line);
    }
    const RenderedTable& t = m_tables[lm.table];
    if (lm.tableRow < 0 ||
        lm.tableRow >= static_cast<int>(t.block.rows.size())) {
        return m_buffer.lineStart(line);
    }
    const core::TableRow& row = t.block.rows[lm.tableRow];
    const std::size_t lineBase = m_buffer.lineStart(line);
    const std::string_view lineText = m_buffer.lineText(line);
    int x = t.x0;
    for (std::size_t c = 0; c < t.cols.size(); ++c) {
        const int cw = t.cols[c].width;
        if (px < x + cw && c < row.cells.size()) {
            const core::TableCell& cell = row.cells[c];
            std::string_view seg =
                lineText.substr(cell.start, cell.length);
            // S8b: y picks the wrapped fragment; its leading space (a
            // consumed break char) maps back to itself, and text beyond
            // the last fragment clamps to cell end.
            const int rowH = std::max(1, lm.height);
            std::string_view useSeg = seg;
            std::size_t segByteBase = 0;
            const RowRender* rr =
                lm.tableRow >= 0 &&
                        lm.tableRow < static_cast<int>(t.rows.size())
                    ? &t.rows[lm.tableRow]
                    : nullptr;
            if (rr && c < rr->byCol.size() &&
                !rr->byCol[c].empty()) {
                const std::size_t lh =
                    static_cast<std::size_t>(
                        std::max(1, m_measurer->lineHeight(LineStyle::Text)));
                std::size_t f = std::max(0, yInLine - 2) / lh;
                if (f >= rr->byCol[c].size()) f = rr->byCol[c].size() - 1;
                const core::CellFragment& fr = rr->byCol[c][f];
                // map fragment cp range back to span bytes via resolver
                const auto rc = core::resolveTableCell(seg);
                std::size_t b0 = rc.cpByte[std::min(
                    fr.cpStart, rc.cpByte.size() - 1)];
                std::size_t b1 = rc.cpByte[std::min(
                    fr.cpStart + fr.cpCount, rc.cpByte.size() - 1)];
                // include the fragment's consumed trailing space so clicks
                // at the end of the line land after the last glyph.
                if (b1 < seg.size() && seg[b1] == ' ') ++b1;
                // include preceding break space if fragment skipped it
                if (b0 > 0 && seg[b0 - 1] == ' ') --b0;
                useSeg = seg.substr(b0, b1 - b0);
                segByteBase = b0;
            }
            const int local = px - x - 5;
            std::size_t lo = 0, hi = codepointCount(useSeg);
            if (local <= 0) {
                return lineBase + cell.start + segByteBase;
            }
            while (lo < hi) {
                const std::size_t mid = (lo + hi + 1) / 2;
                if (m_measurer->xOfCodepoint(useSeg, mid, LineStyle::Text) <=
                    local) {
                    lo = mid;
                } else {
                    hi = mid - 1;
                }
            }
            return lineBase + cell.start + segByteBase +
                   byteOffsetOfCodepoint(useSeg, lo);
        }
        if (px < x + cw) {  // beyond last cell
            const std::size_t end =
                row.cells.empty() ? 0 : row.cells.back().start +
                                          row.cells.back().length;
            return lineBase + end;
        }
        x += cw;
    }
    const std::size_t end = row.cells.empty()
                                ? lineText.size()
                                : row.cells.back().start +
                                      row.cells.back().length;
    return lineBase + end;
}

// ---------- drop & paste ----------
void MarkdownView::dropFiles(const std::vector<wxString>& paths) {
    onDropFiles(paths);
}

void MarkdownView::onDropFiles(const std::vector<wxString>& paths) {
    insertDroppedFiles(paths);
}

void MarkdownView::insertDroppedFiles(const std::vector<wxString>& paths) {
    if (paths.empty()) {
        return;
    }
    const wxString doc = m_path;
    wxString text;
    for (const wxString& p : paths) {
        const wxString name = wxFileName(p).GetFullName();
        wxString rel = p;
        if (!doc.empty()) {
            wxFileName f(p);
            f.MakeRelativeTo(wxFileName(doc).GetPath());
            if (!f.GetFullPath().StartsWith("..")) {
                rel = f.GetFullPath();
            }
        }
        if (core::isImageFile(p.ToUTF8().data())) {
            text += "![" + name + "](" + rel + ")\n\n";
        } else {
            text += "[" + name + "](" + rel + ")\n\n";
        }
    }
    insertAtCaret(std::string(text.ToUTF8().data(), text.ToUTF8().length()));
}

void MarkdownView::pasteImage() {
    if (m_path.empty()) {
        wxMessageBox("Save the document before pasting images.", "TreeMk",
                     wxOK | wxICON_INFORMATION);
        return;
    }
    if (!wxTheClipboard->Open()) {
        return;
    }
    wxBitmapDataObject data;
    const bool ok = wxTheClipboard->GetData(data);
    wxTheClipboard->Close();
    if (!ok) {
        return;
    }
    const wxBitmap bitmap = data.GetBitmap();
    if (!bitmap.IsOk()) {
        return;
    }
    const std::string dir = wxFileName(m_path).GetPathWithSep().ToUTF8().data();
    std::vector<std::string> existing;
    for (wxDir dirList(wxFileName(m_path).GetPathWithSep());
         dirList.IsOpened();) {
        wxString f;
        if (dirList.GetFirst(&f, "image_*.png", wxDIR_FILES)) {
            do {
                existing.push_back(f.ToUTF8().data());
            } while (dirList.GetNext(&f));
        }
        break;
    }
    const std::string name = core::nextImageName(existing);
    const std::string full = dir + name;
    if (!bitmap.ConvertToImage().SaveFile(
            wxString::FromUTF8(full), wxBITMAP_TYPE_PNG)) {
        wxMessageBox("Could not save pasted image.", "TreeMk",
                     wxOK | wxICON_ERROR);
        return;
    }
    insertAtCaret("![" + name + "](images/" + name + ")\n");
}

}  // namespace treemk::ui
