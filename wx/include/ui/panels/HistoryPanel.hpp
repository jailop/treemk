#pragma once

#include <wx/dataview.h>
#include <wx/panel.h>
#include <wx/wx.h>

#include <cstddef>
#include <string>
#include <vector>

#include "treemk/history.hpp"

namespace treemk::ui {

// Navigation-history panel (plan S3, P7): lists the visited files of the
// active tab in visit order; the current cursor entry is marked. Double-click
// / Enter re-opens that entry (the owning window jumps the history cursor).
// Rebuilt on demand from a core::history::NavigationHistory snapshot.
class HistoryPanel : public wxPanel {
public:
    explicit HistoryPanel(wxWindow* parent);

    // Rebuild from a snapshot. `cursor` indexes the current position in
    // `items` (highlighted). Out-of-range cursor is ignored.
    void showFor(const treemk::core::history::NavigationHistory& hist);
    void clear();

private:
    void onActivated(wxDataViewEvent& event);

    wxDataViewListCtrl* m_list = nullptr;
    std::vector<std::string> m_paths;  // row -> full path
};

}  // namespace treemk::ui
