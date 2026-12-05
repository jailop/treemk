#include "treemk/tables.hpp"

#include <cctype>

#include "treemk/fileutils.hpp"

namespace treemk::core {
namespace {

bool isDashRun(std::string_view cell) {
    // GFM delimiter cell: [-:]+ with at least one '-' and colons only at the
    // ends (cmark-gfm pattern :?-+:?).
    std::string_view c = trim(cell);
    if (c.empty()) {
        return false;
    }
    bool anyDash = false;
    for (std::size_t i = 0; i < c.size(); ++i) {
        if (c[i] == '-') {
            anyDash = true;
        } else if (c[i] == ':') {
            if (i != 0 && i + 1 != c.size()) {
                return false;  // colon in the middle
            }
        } else {
            return false;
        }
    }
    return anyDash;
}

Align cellAlign(std::string_view cell) {
    std::string_view c = trim(cell);
    const bool l = !c.empty() && c.front() == ':';
    const bool r = c.size() > 1 && c.back() == ':';
    if (l && r) {
        return Align::Center;
    }
    if (r) {
        return Align::Right;
    }
    return Align::Left;
}

std::vector<std::pair<std::size_t, std::size_t>> splitCells(
    std::string_view line) {
    // Unescaped '|' boundaries; returns [start,end) ranges of raw cells.
    std::vector<std::pair<std::size_t, std::size_t>> ranges;
    std::size_t segStart = 0;
    for (std::size_t i = 0; i < line.size(); ++i) {
        if (line[i] == '\\' && i + 1 < line.size()) {
            ++i;  // skip escaped char
            continue;
        }
        if (line[i] == '|') {
            ranges.emplace_back(segStart, i);
            segStart = i + 1;
        }
    }
    ranges.emplace_back(segStart, line.size());
    // Drop leading/trailing empty segments created by outer pipes.
    if (!ranges.empty() && trim(line.substr(ranges.front().first,
                                            ranges.front().second -
                                                ranges.front().first))
                               .empty()) {
        // Only treat as outer pipe when the line starts with one.
        std::size_t b = 0;
        while (b < line.size() && (line[b] == ' ' || line[b] == '\t')) {
            ++b;
        }
        if (b < line.size() && line[b] == '|') {
            ranges.erase(ranges.begin());
        }
    }
    if (!ranges.empty() && trim(line.substr(ranges.back().first,
                                           ranges.back().second -
                                               ranges.back().first))
                              .empty()) {
        std::size_t e = line.size();
        while (e > 0 && (line[e - 1] == ' ' || line[e - 1] == '\t')) {
            --e;
        }
        if (e > 0 && line[e - 1] == '|') {
            ranges.pop_back();
        }
    }
    return ranges;
}

}  // namespace

bool isTableDelimiterLine(std::string_view line) {
    if (!looksLikeRow(line)) {
        return false;
    }
    auto cells = splitCells(line);
    if (cells.empty()) {
        return false;
    }
    for (const auto& [b, e] : cells) {
        if (!isDashRun(line.substr(b, e - b))) {
            return false;
        }
    }
    return true;
}

std::vector<Align> tableAlignments(std::string_view delimiterLine) {
    std::vector<Align> out;
    if (!isTableDelimiterLine(delimiterLine)) {
        return out;
    }
    for (const auto& [b, e] : splitCells(delimiterLine)) {
        out.push_back(cellAlign(delimiterLine.substr(b, e - b)));
    }
    return out;
}

std::vector<TableCell> tableCells(std::string_view line) {
    std::vector<TableCell> out;
    for (const auto& [rb, re] : splitCells(line)) {
        // Trim whitespace within the raw cell, keeping exact byte spans.
        std::size_t b = rb, e = re;
        while (b < e && (line[b] == ' ' || line[b] == '\t')) {
            ++b;
        }
        while (e > b && (line[e - 1] == ' ' || line[e - 1] == '\t')) {
            --e;
        }
        TableCell cell;
        cell.start = b;
        cell.length = e - b;
        std::string t(line.substr(b, e - b));
        // Resolve \| -> | for the logical text only (span keeps the bytes).
        std::string resolved;
        resolved.reserve(t.size());
        for (std::size_t i = 0; i < t.size(); ++i) {
            if (t[i] == '\\' && i + 1 < t.size() && t[i + 1] == '|') {
                resolved.push_back('|');
                ++i;
            } else {
                resolved.push_back(t[i]);
            }
        }
        cell.text = std::move(resolved);
        out.push_back(std::move(cell));
    }
    return out;
}

namespace {
std::size_t utf8CellNext(std::string_view sv, std::size_t i) {
    // Byte length of the codepoint starting at i (1..4; 1 for invalid).
    const unsigned char c = static_cast<unsigned char>(sv[i]);
    std::size_t n = 1;
    if ((c & 0xE0) == 0xC0) n = 2;
    else if ((c & 0xF0) == 0xE0) n = 3;
    else if ((c & 0xF8) == 0xF0) n = 4;
    if (i + n > sv.size()) return 1;
    return n;
}
}  // namespace

ResolvedCell resolveTableCell(std::string_view span) {
    ResolvedCell r;
    std::size_t i = 0;
    while (i < span.size()) {
        r.cpByte.push_back(i);
        if (span[i] == '\\' && i + 1 < span.size() && span[i + 1] == '|') {
            r.text.push_back('|');
            i += 2;
            continue;
        }
        const std::size_t n = utf8CellNext(span, i);
        r.text.append(span.substr(i, n));
        i += n;
    }
    r.cpByte.push_back(span.size());  // sentinel: end of last codepoint
    return r;
}

std::vector<CellFragment> wrapResolvedCell(const ResolvedCell& cell,
                                           const CellMeasurer& meas,
                                           std::size_t maxWidthPx) {
    std::vector<CellFragment> frags;
    const std::string_view t = cell.text;
    std::size_t totalCps =
        cell.cpByte.empty() ? 0 : cell.cpByte.size() - 1;
    if (t.empty()) {
        return frags;
    }
    if (maxWidthPx == 0 || !meas.advance) {
        frags.push_back({std::string(t), 0, totalCps});
        return frags;
    }
    // Byte map within the RESOLVED text t (spans differ from t's bytes
    // wherever escapes collapsed; cpByte is only for callers' caret use).
    std::vector<std::size_t> rb;
    rb.reserve(totalCps + 1);
    {
        std::size_t k = 0;
        while (k < t.size()) {
            rb.push_back(k);
            k += utf8CellNext(t, k);
        }
    }
    if (rb.size() != totalCps) {  // cpByte said N cps, text says M
        totalCps = rb.size();
    }
    rb.push_back(t.size());
    auto byteOf = [&](std::size_t cp) { return rb[cp <= totalCps ? cp : totalCps]; };
    auto isSpace = [&](std::size_t cp) {
        return cp < totalCps && t[rb[cp]] == ' ';  // space is 1 byte
    };
    auto widthCp = [&](std::size_t from, std::size_t to) -> int {
        if (to <= from) return 0;
        return meas.advance(meas.ctx, t.data() + byteOf(from),
                            byteOf(to) - byteOf(from));
    };
    auto push = [&](std::size_t a, std::size_t b) {  // cp range [a,b)
        while (a < b && isSpace(a)) ++a;      // leading space
        while (b > a && isSpace(b - 1)) --b;  // trailing space
        if (b <= a) return;
        frags.push_back({std::string(t.substr(byteOf(a), byteOf(b) -
                                                  byteOf(a))),
                         a, b - a});
    };

    std::size_t lineCp = 0;  // start of the fragment being filled
    std::size_t i = 0;       // cursor
    while (i < totalCps) {
        if (isSpace(i)) {
            ++i;  // break space: skipped; push() trims, no progress issue
            continue;
        }
        std::size_t wEnd = i;  // end of this word (exclusive)
        while (wEnd < totalCps && !isSpace(wEnd)) ++wEnd;
        // Fragment + word width (inter-word space measured-in: 1px
        // conservative over-estimate, trimmed by push()).
        if (widthCp(lineCp, wEnd) <= static_cast<int>(maxWidthPx)) {
            i = wEnd;
            continue;
        }
        if (lineCp < i) {
            push(lineCp, i);  // close current fragment
            lineCp = i;
            continue;
        }
        // Empty fragment and the bare word is too wide -> hard-split at
        // the largest fitting prefix (always >= 1 cp: progress guaranteed).
        std::size_t lo = 1, hi = wEnd - i;
        while (lo < hi) {
            const std::size_t mid = (lo + hi + 1) / 2;
            if (widthCp(i, i + mid) <= static_cast<int>(maxWidthPx))
                lo = mid;
            else
                hi = mid - 1;
        }
        push(i, i + lo);
        i += lo;
        lineCp = i;
    }
    push(lineCp, i);
    return frags;
}

bool parseTableBlock(std::string_view text, std::size_t headerLine,
                     TableBlock& out) {
    // Line index (cheap scan; caller already knows headerLine).
    std::vector<std::size_t> starts{0};
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\n') {
            starts.push_back(i + 1);
        }
    }
    auto lineAt = [&](std::size_t idx) -> std::string_view {
        if (idx >= starts.size()) {
            return {};
        }
        std::size_t b = starts[idx];
        std::size_t e = idx + 1 < starts.size() ? starts[idx + 1] - 1
                                                : text.size();
        return text.substr(b, e - b);
    };
    if (headerLine + 1 >= starts.size()) {
        return false;
    }
    const std::string_view header = lineAt(headerLine);
    const std::string_view delim = lineAt(headerLine + 1);
    if (!looksLikeRow(header) || !isTableDelimiterLine(delim)) {
        return false;
    }
    out = TableBlock();
    out.startLine = headerLine;
    out.aligns = tableAlignments(delim);
    out.columns = out.aligns.size();

    auto push = [&](std::size_t lineIdx, bool headerRow, bool delimRow) {
        TableRow r;
        r.line = lineIdx;
        r.cells = tableCells(lineIdx < starts.size() ? lineAt(lineIdx)
                                                     : std::string_view());
        r.header = headerRow;
        r.delimiter = delimRow;
        out.rows.push_back(std::move(r));
        out.endLine = lineIdx;
    };
    push(headerLine, true, false);
    push(headerLine + 1, false, true);
    for (std::size_t i = headerLine + 2; i < starts.size(); ++i) {
        const std::string_view line = lineAt(i);
        if (!looksLikeRow(line) || trim(line).empty()) {
            break;
        }
        if (isTableDelimiterLine(line)) {
            break;  // another table starting; keep blocks separate
        }
        push(i, false, false);
    }
    return out.rows.size() >= 2;
}

}  // namespace treemk::core
