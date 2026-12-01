#pragma once

#include <wx/dir.h>
#include <wx/fswatcher.h>
#include <wx/treelist.h>
#include <wx/wx.h>

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace treemk::app {
class AppContext;
}

namespace treemk::ui {

wxDECLARE_EVENT(TREEMK_EVT_TREE_OPEN, wxCommandEvent);  // GetString()=path

// Workspace file tree (plan S2.1): wxTreeListCtrl populated to a depth limit,
// dotfile toggle, recursive fuzzy filter (core/fuzzy), watcher-driven
// coalesced refresh, context menu new/rename/delete/open-with.
// Deviation from plan: lazy per-node loading deferred — full rebuild is one
// directory walk; revisit with a wxDataViewModel if trees grow huge.
class FileTreePanel : public wxPanel {
public:
    FileTreePanel(wxWindow* parent, treemk::app::AppContext& ctx);

    void setRoot(const wxString& root);
    const wxString& root() const { return m_root; }
    void noteSelfWrite(const wxString& path);
    // Fuzzy-match workspace files (quick open / filter sharing the walk).
    std::vector<wxString> findFiles(std::string_view query,
                                    std::size_t limit) const;

private:
    struct Row {
        wxString path;
        bool isDir = false;
    };

    void rebuildTree();
    void addChildren(const wxTreeListItem& parent, const wxString& dir,
                     int depth);
    void collectInto(const wxString& dir, int depth,
                     std::vector<wxString>& out) const;
    void applyFilter(const wxString& query);
    bool hidden(const wxString& name) const;
    static std::uintptr_t key(const wxTreeListItem& item) {
        return reinterpret_cast<std::uintptr_t>(
            static_cast<wxTreeListModelNode*>(item));
    }
    const Row* rowFor(const wxTreeListItem& item) const;

    void onItemActivated(wxTreeListEvent& event);
    void onContextMenu(wxTreeListEvent& event);
    void onFilterText(wxCommandEvent& event);
    void onFilterChar(wxKeyEvent& event);
    void onWatcherTimer(wxTimerEvent& event);
    void onWatcherEvent(wxFileSystemWatcherEvent& event);

    treemk::app::AppContext& m_ctx;
    wxTreeListCtrl* m_tree = nullptr;
    wxTextCtrl* m_filter = nullptr;
    wxFileSystemWatcher* m_watcher = nullptr;
    wxTimer m_coalesce;
    wxString m_root;
    bool m_showHidden = false;
    bool m_filterMode = false;
    std::unordered_map<std::uintptr_t, Row> m_rows;
};

}  // namespace treemk::ui
