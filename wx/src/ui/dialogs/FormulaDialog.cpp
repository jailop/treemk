#include "ui/dialogs/FormulaDialog.hpp"

#include <wx/choice.h>
#include <wx/sizer.h>
#include <wx/statline.h>

#include "ui/editor/MarkdownView.hpp"

namespace treemk::ui {

FormulaDialog::FormulaDialog(wxWindow* parent, MarkdownView* view)
    : wxDialog(parent, wxID_ANY, "Insert Formula / Diagram",
               wxDefaultPosition, {460, 340}) {
    auto* outer = new wxBoxSizer(wxVERTICAL);
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    row->Add(new wxStaticText(this, wxID_ANY, "  Type: "), 0,
             wxALIGN_CENTER_VERTICAL);
    auto* kind = new wxChoice(this, wxID_ANY);
    kind->Append("Inline math  $…$");
    kind->Append("Display math  $$…$$");
    kind->Append("Mermaid diagram");
    kind->SetSelection(1);
    row->Add(kind, 1, wxEXPAND | wxRIGHT, 12);
    outer->Add(row, 0, wxEXPAND | wxALL, 10);

    auto* text = new wxTextCtrl(
        this, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
        wxTE_MULTILINE | wxTE_DONTWRAP);
    text->SetHint("e.g.  \\int_0^1 x^2 dx = \\frac{1}{3}\n"
                  "or    graph TD; A-->B;");
    outer->Add(text, 1, wxEXPAND | wxLEFT | wxRIGHT, 10);
    outer->Add(new wxStaticLine(this), 0, wxEXPAND | wxALL, 8);
    outer->Add(CreateButtonSizer(wxOK | wxCANCEL), 0,
               wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10);
    SetSizer(outer);

    Bind(wxEVT_BUTTON,
         [=, this](wxCommandEvent&) {
             const std::string src =
                 std::string(text->GetValue().ToUTF8().data(),
                             text->GetValue().ToUTF8().length());
             std::string trimmed = src;
             while (!trimmed.empty() &&
                    (trimmed.back() == '\n' || trimmed.back() == ' ')) {
                 trimmed.pop_back();
             }
             if (trimmed.empty()) {
                 EndModal(wxID_CANCEL);
                 return;
             }
             std::string insert;
             switch (kind->GetSelection()) {
                 case 0:
                     insert = "$" + trimmed + "$";
                     break;
                 case 1:
                     insert = "\\n\\n$$\\n" + trimmed + "\\n$$\\n\\n";
                     break;
                 default:
                     insert = "\\n\\n```mermaid\\n" + trimmed +
                              "\\n```\\n\\n";
                     break;
             }
             view->insertText(insert);
             EndModal(wxID_OK);
         },
         wxID_OK);
}

}  // namespace treemk::ui
