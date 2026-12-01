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
