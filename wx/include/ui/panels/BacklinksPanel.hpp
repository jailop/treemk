#pragma once

#include <wx/dataview.h>
#include <wx/panel.h>
#include <wx/wx.h>

#include <vector>

#include "treemk/backlinks.hpp"

namespace treemk::ui {

// Backlinks panel (plan S6.7): lists workspace files that link to the active
// document; double-click/Enter opens the linking file. The index itself is
// built once per folder open by MainWindow and handed in (core/backlinks).
class BacklinksPanel : public wxPanel {
public:
    explicit BacklinksPanel(wxWindow* parent);

    // Show backlinks of `file`; `index` must outlive the display call.
    void showFor(const wxString& file,
                 const treemk::core::backlinks::BacklinkIndex& index);
    void clear();

private:
    void onActivated(wxDataViewEvent& event);

    wxDataViewListCtrl* m_list = nullptr;
    wxString m_currentFile;
    std::vector<wxString> m_paths;  // row -> full path
};

}  // namespace treemk::ui
