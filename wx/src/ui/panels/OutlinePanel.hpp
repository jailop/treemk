#pragma once

#include <wx/treectrl.h>
#include <wx/panel.h>
#include <wx/wx.h>

namespace treemk::ui {

wxDECLARE_EVENT(TREEMK_EVT_OUTLINE_JUMP, wxCommandEvent);

class MarkdownView;

// Document outline (plan S3.6): headings from core::extractOutline; click
// jumps the editor to the heading (MarkdownView::jumpToHeading). Rebuilds on
// demand (tab switch / edit) — cheap: one scan of the buffer.
class OutlinePanel : public wxPanel {
public:
    explicit OutlinePanel(wxWindow* parent);

    void setView(MarkdownView* view);  // nullptr clears
    void refreshFromView();
    // (event id line column carried via Int = document line)


private:
    void onSelect(wxTreeEvent& event);

    wxTreeCtrl* m_tree = nullptr;
    MarkdownView* m_view = nullptr;
};

}  // namespace treemk::ui
