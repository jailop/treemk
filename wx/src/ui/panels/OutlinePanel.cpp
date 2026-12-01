#include "ui/panels/OutlinePanel.hpp"

#include "treemk/markdown.hpp"
#include "ui/editor/MarkdownView.hpp"

#include <wx/sizer.h>

namespace treemk::ui {

wxDEFINE_EVENT(TREEMK_EVT_OUTLINE_JUMP, wxCommandEvent);

namespace {
struct LineData : public wxTreeItemData {
    std::size_t line = 0;
    explicit LineData(std::size_t l) : line(l) {}
};
}  // namespace

OutlinePanel::OutlinePanel(wxWindow* parent) : wxPanel(parent, wxID_ANY) {
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    m_tree = new wxTreeCtrl(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                            wxTR_HAS_BUTTONS | wxTR_HIDE_ROOT |
                                wxTR_SINGLE | wxBORDER_NONE);
    sizer->Add(m_tree, 1, wxEXPAND);
    SetSizer(sizer);
    m_tree->AddRoot("outline");
    m_tree->Bind(wxEVT_TREE_SEL_CHANGED, &OutlinePanel::onSelect, this);
}

void OutlinePanel::setView(MarkdownView* view) {
    m_view = view;
    refreshFromView();
}

void OutlinePanel::refreshFromView() {
    m_tree->DeleteChildren(m_tree->GetRootItem());
    if (!m_view) {
        return;
    }
    const std::string text = m_view->text();
    // Indent by heading level using a lightweight hierarchy: push level roots.
    std::vector<std::pair<int, wxTreeItemId>> stack;
    for (const auto& h : core::extractOutline(text)) {
        while (!stack.empty() && stack.back().first >= h.level) {
            stack.pop_back();
        }
        const wxTreeItemId parent =
            stack.empty() ? m_tree->GetRootItem() : stack.back().second;
        wxTreeItemId item = m_tree->AppendItem(
            parent, wxString::FromUTF8(h.title) + "  " +
                        wxString::Format("H%d", h.level),
            -1, -1, new LineData(h.line));
        stack.emplace_back(h.level, item);
    }
    m_tree->ExpandAll();
}

void OutlinePanel::onSelect(wxTreeEvent& event) {
    const wxTreeItemId item = event.GetItem();
    if (!item.IsOk()) {
        return;
    }
    wxTreeItemData* data = m_tree->GetItemData(item);
    if (!data) {
        return;
    }
    const std::size_t line = static_cast<LineData*>(data)->line;
    wxCommandEvent ev(TREEMK_EVT_OUTLINE_JUMP, GetId());
    ev.SetInt(static_cast<int>(line));
    ev.SetEventObject(this);
    GetEventHandler()->ProcessEvent(ev);
}

}  // namespace treemk::ui
