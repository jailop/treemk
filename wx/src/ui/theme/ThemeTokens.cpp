#include "ui/theme/ThemeTokens.hpp"

namespace treemk::ui {
namespace P = treemk::core::palette;

wxFont ThemeTokens::makeBody(int pointSize, const wxString& face) {
    wxFontInfo info(pointSize > 0 ? pointSize : 11);
    if (!face.empty()) {
        info.FaceName(face);
    } else {
        info.Family(wxFONTFAMILY_DEFAULT);
    }
    return wxFont(info);
}

static wxFont defaultBody() {
    return wxFont(wxFontInfo(11).Family(wxFONTFAMILY_DEFAULT));
}
static wxFont defaultMono() {
    return wxFont(wxFontInfo(11).Family(wxFONTFAMILY_TELETYPE));
}

ThemeTokens ThemeTokens::light() {
    ThemeTokens t;
    t.background = colourOf(P::kLightBackground);
    t.text = colourOf(P::kLightText);
    t.secondary = colourOf(P::kLightSecondary);
    t.selection = colourOf(P::kLightSelection);
    t.selectionText = colourOf(P::kLightSelectionText);
    t.currentLine = colourOf(P::kLightCurrentLine);
    t.caret = t.text;
    t.heading = colourOf(P::kLightHeading);
    t.link = colourOf(P::kLightLink);
    t.code = colourOf(P::kLightCode);
    t.codeBackground = colourOf(P::kLightCodeBackground);
    t.blockquote = colourOf(P::kLightBlockquote);
    t.listMarker = colourOf(P::kLightListMarker);
    t.subtleMarkup = colourOf(P::kLightSubtleMarkup);
    t.border = colourOf(P::kLightBorder);
    t.brokenLink = colourOf(P::kLightBrokenLink);
    t.tableHeaderBg = colourOf(P::kLightBackgroundAlt);
    t.bodyFont = defaultBody();
    t.monoFont = defaultMono();
    return t;
}

ThemeTokens ThemeTokens::dark() {
    ThemeTokens t;
    t.background = colourOf(P::kDarkBackground);
    t.text = colourOf(P::kDarkText);
    t.secondary = colourOf(P::kDarkSecondary);
    t.selection = colourOf(P::kDarkSelection);
    t.selectionText = colourOf(P::kDarkSelectionText);
    t.currentLine = colourOf(P::kDarkCurrentLine);
    t.caret = t.text;
    t.heading = colourOf(P::kDarkHeading);
    t.link = colourOf(P::kDarkLink);
    t.code = colourOf(P::kDarkCode);
    t.codeBackground = colourOf(P::kDarkCodeBackground);
    t.blockquote = colourOf(P::kDarkBlockquote);
    t.listMarker = colourOf(P::kDarkListMarker);
    t.subtleMarkup = colourOf(P::kDarkSubtleMarkup);
    t.border = colourOf(P::kDarkBorder);
    t.brokenLink = colourOf(P::kDarkBrokenLink);
    t.tableHeaderBg = colourOf(P::kDarkBackgroundAlt);
    t.bodyFont = defaultBody();
    t.monoFont = defaultMono();
    return t;
}

ThemeTokens ThemeTokens::sepia() {
    ThemeTokens t = light();
    t.background = colourOf(P::kSepiaBackground);
    t.text = colourOf(P::kSepiaText);
    t.caret = t.text;
    t.brokenLink = colourOf(P::kSepiaBrokenLink);
    t.tableHeaderBg = colourOf(P::kSepiaBackgroundAlt);
    return t;
}

}  // namespace treemk::ui
