#include "ui/panels/HistoryPanel.hpp"

#include <wx/filename.h>
#include <wx/sizer.h>

namespace treemk::ui {

HistoryPanel::HistoryPanel(wxWindow* parent) : wxPanel(parent, wxID_ANY) {
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    m_list = new wxDataViewListCtrl(this, wxID_ANY);
    m_list->AppendTextColumn("Visited", wxDATAVIEW_CELL_INERT, 240);
    sizer->Add(m_list, 1, wxEXPAND);
    SetSizer(sizer);
    m_list->Bind(wxEVT_DATAVIEW_ITEM_ACTIVATED,
                 &HistoryPanel::onActivated, this);
}

void HistoryPanel::showFor(
    const treemk::core::history::NavigationHistory& hist) {
    m_list->DeleteAllItems();
    m_paths.clear();
    const std::size_t cur = hist.cursor();
    const std::vector<std::string>& items = hist.items();
    std::size_t row = 0;
    for (const std::string& path : items) {
        m_paths.push_back(path);
        // Mark the current cursor entry so back/forward position is visible.
        wxString label = wxFileName(wxString::FromUTF8(path)).GetFullName();
        if (row == cur) {
            label = "> " + label;
        }
        wxVector<wxVariant> data;
        data.push_back(wxVariant(label));
        m_list->AppendItem(data);
        ++row;
    }
}

void HistoryPanel::clear() {
    m_list->DeleteAllItems();
    m_paths.clear();
}

void HistoryPanel::onActivated(wxDataViewEvent& event) {
    const long r = m_list->ItemToRow(event.GetItem());
    if (r < 0 || r >= static_cast<long>(m_paths.size())) {
        return;
    }
    wxCommandEvent ev(wxEVT_COMMAND_MENU_SELECTED, GetId());
    ev.SetString(wxString::FromUTF8(m_paths[static_cast<std::size_t>(r)]));
    // Int carries the row so the owner can jumpTo that absolute index.
    ev.SetInt(static_cast<int>(r));
    ev.SetEventObject(this);
    GetEventHandler()->ProcessEvent(ev);
}

}  // namespace treemk::ui
