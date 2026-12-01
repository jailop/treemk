#include "treemk/html.hpp"

#include <md4c-html.h>

namespace treemk::core {
namespace {

void sink(const MD_CHAR* text, MD_SIZE size, void* userdata) {
    static_cast<std::string*>(userdata)->append(text, static_cast<size_t>(size));
}

}  // namespace

std::string markdownToHtml(std::string_view markdown, unsigned flags) {
    // Flag bits documented in html.hpp; defaults mirror the reference
    // app's preview parser (tables, strikethrough, wikilinks, latex spans,
    // tasklists, permissive autolinks).
    int parserFlags = MD_FLAG_TABLES | MD_FLAG_STRIKETHROUGH |
                      MD_FLAG_WIKILINKS | MD_FLAG_LATEXMATHSPANS |
                      MD_FLAG_TASKLISTS |
                      MD_FLAG_PERMISSIVEURLAUTOLINKS |
                      MD_FLAG_PERMISSIVEEMAILAUTOLINKS |
                      MD_FLAG_PERMISSIVEWWWAUTOLINKS;
    if (flags & 4u) {
        parserFlags |= MD_FLAG_UNDERLINE;
    }
    if (flags & 64u) {
        parserFlags |= MD_FLAG_NOHTMLBLOCKS | MD_FLAG_NOHTMLSPANS;
    }
    std::string out;
    if (md_html(reinterpret_cast<const MD_CHAR*>(markdown.data()),
                static_cast<MD_SIZE>(markdown.size()), sink, &out,
                static_cast<unsigned>(parserFlags),
                MD_HTML_FLAG_SKIP_UTF8_BOM) != 0) {
        return {};
    }
    return out;
}

}  // namespace treemk::core
