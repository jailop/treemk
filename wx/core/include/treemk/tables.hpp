#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace treemk::core {

// GFM pipe tables (plan S4.3). Source lines keep their literal bytes; these
// helpers expose the cell geometry the renderer paints over.

enum class Align : unsigned char { Left, Center, Right };

inline bool looksLikeRow(std::string_view line) {
    return !line.empty() && line.find('|') != std::string_view::npos;
}

// true for lines like "|---|:--:|--:|" (the delimiter row).
bool isTableDelimiterLine(std::string_view line);

// Alignments from a delimiter row (per column). Empty if not a delimiter.
std::vector<Align> tableAlignments(std::string_view delimiterLine);

struct TableCell {
    std::size_t start = 0;  // byte span of the cell CONTENT in the line
    std::size_t length = 0;
    std::string text;       // trimmed content ('|' escapes resolved)
};

// Split one table row into cells (line-local offsets). The outer pipes are
// optional; "\|" inside a cell is an escaped pipe (keeps the backslash bytes
// inside the span so painting stays position-exact).
std::vector<TableCell> tableCells(std::string_view line);

struct TableRow {
    std::size_t line = 0;  // document line index
    std::vector<TableCell> cells;
    bool header = false;
    bool delimiter = false;
};

struct TableBlock {
    std::size_t startLine = 0;      // header line
    std::size_t endLine = 0;        // last data line (inclusive)
    std::size_t columns = 0;
    std::vector<Align> aligns;      // size == columns (default Left)
    std::vector<TableRow> rows;     // includes header + delimiter rows
};

// Detect the maximal table block starting at headerLine (header row must be
// followed by a valid delimiter row). Returns false unless a table is found.
bool parseTableBlock(std::string_view text, std::size_t headerLine,
                     TableBlock& out);

}  // namespace treemk::core
