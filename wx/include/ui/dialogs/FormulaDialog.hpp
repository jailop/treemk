#pragma once

#include <wx/dialog.h>
#include <wx/wx.h>

namespace treemk::ui {

class MarkdownView;

// Insert formula / diagram dialog (plan S5.5): TeX (inline/display) or a
// Mermaid block; inserts the markdown source at the caret — the S5
// prerender pipeline turns it into an image on the next layout.
class FormulaDialog : public wxDialog {
public:
    FormulaDialog(wxWindow* parent, MarkdownView* view);
};

}  // namespace treemk::ui
