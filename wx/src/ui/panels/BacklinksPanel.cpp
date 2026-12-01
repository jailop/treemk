#include "ui/panels/BacklinksPanel.hpp"

#include <wx/filename.h>
#include <wx/sizer.h>

namespace treemk::ui {

BacklinksPanel::BacklinksPanel(wxWindow* parent) : wxPanel(parent, wxID_ANY) {
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    m_list = new wxDataViewListCtrl(this, wxID_ANY);
    m_list->AppendTextColumn("Linked from", wxDATAVIEW_CELL_INERT, 240);
    sizer->Add(m_list, 1, wxEXPAND);
    SetSizer(sizer);
    m_list->Bind(wxEVT_DATAVIEW_ITEM_ACTIVATED,
                 &BacklinksPanel::onActivated, this);
}

void BacklinksPanel::showFor(
    const wxString& file,
    const treemk::core::backlinks::BacklinkIndex& index) {
    m_currentFile = file;
    m_list->DeleteAllItems();
    m_paths.clear();
    if (file.empty()) {
        return;
    }
    for (const std::string& src : index.backlinksOf(file.ToUTF8().data())) {
        wxString full = wxString::FromUTF8(src);
        m_paths.push_back(full);
        wxVector<wxVariant> row;
        row.push_back(wxVariant(wxFileName(full).GetFullName()));
        m_list->AppendItem(row);
    }
}

void BacklinksPanel::clear() {
    m_list->DeleteAllItems();
    m_paths.clear();
    m_currentFile.Clear();
}

void BacklinksPanel::onActivated(wxDataViewEvent& event) {
    const long row = m_list->ItemToRow(event.GetItem());
    if (row < 0 || row >= static_cast<long>(m_paths.size())) {
        return;
    }
    wxCommandEvent ev(wxEVT_COMMAND_MENU_SELECTED, GetId());
    ev.SetString(m_paths[static_cast<size_t>(row)]);
    ev.SetEventObject(this);
    GetEventHandler()->ProcessEvent(ev);
}

}  // namespace treemk::ui
