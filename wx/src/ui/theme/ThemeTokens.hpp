#pragma once

#include <wx/colour.h>
#include <wx/font.h>

#include "treemk/tokens.hpp"

namespace treemk::ui {

// Resolved colors/fonts for painting; values sourced from
// tests/baselines/theme/colors.md (D5). MarkdownView paints with these.
struct ThemeTokens {
    static ThemeTokens light();
    static ThemeTokens dark();
    static ThemeTokens sepia();
    static wxFont makeBody(int pointSize, const wxString& face);

    wxColour background;
    wxColour text;
    wxColour secondary;
    wxColour selection;
    wxColour selectionText;
    wxColour currentLine;
    wxColour caret;
    wxColour heading;
    wxColour link;
    wxColour code;
    wxColour codeBackground;
    wxColour blockquote;
    wxColour listMarker;
    wxColour subtleMarkup;
    wxColour border;
    wxColour brokenLink;
    wxColour tableHeaderBg;
    wxFont bodyFont;
    wxFont monoFont;
};

inline wxColour colourOf(const treemk::core::Rgb& c) {
    return wxColour(c.r, c.g, c.b);
}

}  // namespace treemk::ui
