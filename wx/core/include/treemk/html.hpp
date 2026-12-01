#pragma once

#include <string>
#include <string_view>

// md4c-based markdown -> HTML (help viewer, include rendering). Toolkit-free.
// The app renders HTML fragments via wxHtmlWindow (docs/help/*.md at S7.4).
namespace treemk::core {

// flags: bit0 tables, bit1 strikethrough, bit2 underline, bit3 autolinks,
// bit4 permissive autolinks, bit5 tasklists-like (see impl).
std::string markdownToHtml(std::string_view markdown, unsigned flags = 0);

}  // namespace treemk::core
