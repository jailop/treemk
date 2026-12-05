#pragma once

#include <wx/aui/aui.h>
#include <wx/frame.h>
#include <wx/filehistory.h>
#include <wx/timer.h>
#include <wx/wx.h>

#include <map>
#include <memory>
#include <unordered_map>

#include "treemk/backlinks.hpp"

#include "treemk/history.hpp"

#include "ui/editor/MarkdownView.hpp"

namespace treemk::app {
class AppContext;
}

namespace treemk::ui {

class FileTreePanel;
class OutlinePanel;
class BacklinksPanel;
class HistoryPanel;

// S1 main window: AUI notebook of MarkdownView tabs, open/save/recent files,
// session restore, external-change prompt, find bar.
class MainWindow : public wxFrame {
public:
    explicit MainWindow(treemk::app::AppContext& ctx);

    void openFile(const wxString& path, bool newTab = true);
    // Opens in the current tab (history navigation); false if cancelled.
    bool openInActiveTab(const wxString& path);

private:
    MarkdownView* active() const;
    ThemeTokens themeTokens() const;
    void applyOptions(MarkdownView* view);
    wxString m_prerenderCache;
    wxString m_prerenderTools;
    void newTab();
    void onCloseBook(wxAuiNotebookEvent& event);
    void onPageChanged(wxAuiNotebookEvent& event);
    void updateTitle();
    void markDirty(MarkdownView* view);
    void refreshTabTitle(MarkdownView* view);

    void onNew(wxCommandEvent&);
    void onOpen(wxCommandEvent&);
    void onSave(wxCommandEvent&);
    void onSaveAs(wxCommandEvent&);
    void onQuit(wxCommandEvent&);
    void onFind(wxCommandEvent&);
    void onFindNext(wxCommandEvent&);
    void bindLinkEvents(MarkdownView* view);
    void onLink(MarkdownView* view, const wxString& target, int kind);
    void showFindBar();
    void hideFindBar();
    void runFind(bool backwards);
    void doReplace(bool all);
    void onToggleFocusMode(wxCommandEvent&);
    void setFocusMode(bool on);
    void onRecent(wxCommandEvent&);
    void onOpenFolder(wxCommandEvent&);
    void onTreeOpen(wxCommandEvent&);
    void pushHistory(MarkdownView* view, const wxString& path);
    void navigate(bool backwards);
    void onQuickOpen(wxCommandEvent&);
    void onBack(wxCommandEvent&);
    void onForward(wxCommandEvent&);
    void onRecentFolder(wxCommandEvent&);
    void rebuildRecentFoldersMenu();
    void refreshOutline();
    void onOutlineJump(wxCommandEvent& event);
    void onToggleOutline(wxCommandEvent&);
    void onThemeChoice(wxCommandEvent&);
    void trainWorkspace();
    void buildBacklinkIndex();
    void refreshBacklinks();
    void onBacklinkActivate(wxCommandEvent&);
    void refreshHistory();
    void onHistoryActivate(wxCommandEvent&);
    void onExportHtml(wxCommandEvent&);
    void onExportPdf(wxCommandEvent&);
    void onExportDocx(wxCommandEvent&);
    void onExportTxt(wxCommandEvent&);
    void startExport(const wxString& outExt, int kind);
    bool mermaidFilterAvailable();
    std::shared_ptr<bool> m_exportingFlag = std::make_shared<bool>(false);
    void onSettings(wxCommandEvent&);
    void onSearchWorkspace(wxCommandEvent&);

    bool confirmDiscard(MarkdownView* view);
    bool saveView(MarkdownView* view, bool forcePrompt);
    void addRecent(const wxString& path);
    void saveSession();
    void restoreSession();

    void checkExternalChanges(wxTimerEvent& event);
    // Single-instance forwarding (S8 P5): drain ~/.config/TreeMk/
    // pending-open.txt written by secondary invocations (atomic rename
    // first, so concurrent appenders never lose entries).
    void consumePendingFiles();

    treemk::app::AppContext& m_ctx;
    wxAuiManager m_aui;
    wxAuiNotebook* m_notebook = nullptr;
    FileTreePanel* m_tree = nullptr;
    OutlinePanel* m_outline = nullptr;
    BacklinksPanel* m_backlinks = nullptr;
    HistoryPanel* m_hist = nullptr;
    wxNotebook* m_side = nullptr;
    treemk::core::backlinks::BacklinkIndex m_backlinkIndex;
    wxFileHistory m_history;
    std::unordered_map<wxWindowID, long long> m_externalMTime;
    std::unordered_map<wxWindowID, treemk::core::history::NavigationHistory>
        m_nav;
    wxMenu* m_recentFoldersMenu = nullptr;
    wxTimer m_pollTimer;
    bool m_quitting = false;
    bool m_navigating = false;
    int m_pendingSeq = 0;
    bool m_focusMode = false;
    bool m_sideShownBeforeFocus = false;
    bool m_exporting = false;  // guarded via shared_ptr in async callbacks
    int m_mermaidFilter = -1;  // -1 unknown, 0 no, 1 yes
    wxString m_lastFind;
    wxPanel* m_findBar = nullptr;
    wxTextCtrl* m_findEdit = nullptr;
    wxTextCtrl* m_replaceEdit = nullptr;
    wxStaticText* m_findLabel = nullptr;
};

}  // namespace treemk::ui
