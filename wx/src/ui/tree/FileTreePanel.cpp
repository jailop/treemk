#include "ui/tree/FileTreePanel.hpp"

#include <algorithm>
#include <filesystem>

#include <wx/textdlg.h>
#include <wx/fswatcher.h>
#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/utils.h>

#include "ui/FmReveal.hpp"
#include "app/AppContext.hpp"
#include "treemk/fuzzy.hpp"
#include "treemk/fileutils.hpp"
#include "treemk/links.hpp"
#include "treemk/settings.hpp"

namespace fs = std::filesystem;
namespace treemk::ui {

wxDEFINE_EVENT(TREEMK_EVT_TREE_OPEN, wxCommandEvent);

namespace {
constexpr int kMaxBuildDepth = 4;
}

FileTreePanel::FileTreePanel(wxWindow* parent, treemk::app::AppContext& ctx)
    : wxPanel(parent, wxID_ANY), m_ctx(ctx) {
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    m_filter = new wxTextCtrl(this, wxID_ANY);
    m_filter->SetHint("Filter files (fuzzy)...");
    sizer->Add(m_filter, 0, wxEXPAND | wxALL, 4);

    m_tree = new wxTreeListCtrl(this, wxID_ANY, wxDefaultPosition,
                                wxDefaultSize, wxTL_SINGLE);
    m_tree->AppendColumn("Files");
    sizer->Add(m_tree, 1, wxEXPAND);
    SetSizer(sizer);

    m_tree->Bind(wxEVT_TREELIST_ITEM_ACTIVATED,
                 &FileTreePanel::onItemActivated, this);
    m_tree->Bind(wxEVT_TREELIST_ITEM_CONTEXT_MENU,
                 &FileTreePanel::onContextMenu, this);
    m_filter->Bind(wxEVT_TEXT, &FileTreePanel::onFilterText, this);
    m_filter->Bind(wxEVT_CHAR_HOOK, &FileTreePanel::onFilterChar, this);

    m_coalesce.SetOwner(this, 2);
    Bind(wxEVT_TIMER, &FileTreePanel::onWatcherTimer, this, 2);
    m_watcher = new wxFileSystemWatcher;
    m_watcher->SetOwner(this);
    Bind(wxEVT_FSWATCHER, &FileTreePanel::onWatcherEvent, this);
}

bool FileTreePanel::hidden(const wxString& name) const {
    return !m_showHidden && name.StartsWith(".");
}

const FileTreePanel::Row* FileTreePanel::rowFor(
    const wxTreeListItem& item) const {
    auto it = m_rows.find(key(item));
    return it == m_rows.end() ? nullptr : &it->second;
}

void FileTreePanel::setRoot(const wxString& root) {
    m_root = root;
    m_watcher->RemoveAll();
    rebuildTree();
    if (!root.empty() && wxFileName::DirExists(root)) {
        m_watcher->AddTree(root, wxFSW_EVENT_CREATE | wxFSW_EVENT_DELETE |
                                     wxFSW_EVENT_RENAME | wxFSW_EVENT_MODIFY);
    }
}

void FileTreePanel::rebuildTree() {
    m_tree->DeleteAllItems();
    m_rows.clear();
    m_filterMode = false;
    if (m_root.empty() || !wxFileName::DirExists(m_root)) {
        return;
    }
    addChildren(m_tree->GetRootItem(), m_root, 0);
}

void FileTreePanel::addChildren(const wxTreeListItem& parent,
                                const wxString& dir, int depth) {
    wxArrayString dirs, files;
    wxDir d(dir);
    if (!d.IsOpened()) {
        return;
    }
    wxString name;
    if (d.GetFirst(&name, "*", wxDIR_DIRS)) {
        do {
            if (!hidden(name)) {
                dirs.Add(name);
            }
        } while (d.GetNext(&name));
    }
    if (d.GetFirst(&name, "*", wxDIR_FILES)) {
        do {
            if (!hidden(name)) {
                files.Add(name);
            }
        } while (d.GetNext(&name));
    }
    std::sort(dirs.begin(), dirs.end());
    std::sort(files.begin(), files.end());

    for (const wxString& sub : dirs) {
        const wxString full = wxFileName(dir, sub).GetFullPath();
        const wxTreeListItem node = m_tree->AppendItem(parent, sub + "/");
        m_rows[key(node)] = {full, true};
        if (depth < kMaxBuildDepth) {
            addChildren(node, full, depth + 1);
        }
    }
    for (const wxString& f : files) {
        const wxTreeListItem node = m_tree->AppendItem(parent, f);
        m_rows[key(node)] = {wxFileName(dir, f).GetFullPath(), false};
    }
}

void FileTreePanel::onItemActivated(wxTreeListEvent& event) {
    const Row* row = rowFor(event.GetItem());
    if (!row || row->isDir || row->path.empty()) {
        return;
    }
    wxCommandEvent ev(TREEMK_EVT_TREE_OPEN, GetId());
    ev.SetString(row->path);
    ev.SetEventObject(this);
    GetEventHandler()->ProcessEvent(ev);
}

void FileTreePanel::onContextMenu(wxTreeListEvent& event) {
    const wxTreeListItem item = event.GetItem();
    const Row* row = rowFor(item);
    if (!row || row->path.empty()) {
        return;
    }
    const bool isDir = row->isDir;
    const wxString path = row->path;

    wxMenu menu;
    menu.Append(1, isDir ? "New file here" : "Rename...");
    if (!isDir) {
        menu.Append(2, "Delete");
        menu.Append(3, "Open with default app");
    }
    menu.Append(4, m_showHidden ? "Hide dotfiles" : "Show dotfiles");
    menu.Append(5, "Reveal in File Manager");

    switch (m_tree->GetPopupMenuSelectionFromUser(menu,
                                                 wxGetMousePosition())) {
        case 1:
            if (isDir) {
                wxTextEntryDialog dlg(this, "File name:", "New file");
                if (dlg.ShowModal() != wxID_OK) {
                    return;
                }
                wxString name = dlg.GetValue().Trim(true).Trim(false);
                if (name.empty()) {
                    return;
                }
                if (!name.Contains(".")) {
                    name += ".md";
                }
                const wxString full = wxFileName(path, name).GetFullPath();
                const std::string fullStd = full.ToUTF8().data();
                auto r = treemk::core::createFileWithDirectories(
                    fullStd,
                    treemk::core::links::initialFileContent(std::string(), fullStd));
                if (r.success) {
                    rebuildTree();
                    wxCommandEvent ev(TREEMK_EVT_TREE_OPEN, GetId());
                    ev.SetString(full);
                    GetEventHandler()->ProcessEvent(ev);
                } else {
                    wxMessageBox(wxString::FromUTF8(r.error), "TreeMk");
                }
            } else {
                wxTextEntryDialog dlg(this, "New name:", "Rename",
                                      wxFileName(path).GetFullName());
                if (dlg.ShowModal() != wxID_OK || dlg.GetValue().empty()) {
                    return;
                }
                const wxString target =
                    wxFileName(path).GetPathWithSep() + dlg.GetValue();
                std::error_code ec;
                fs::rename(path.ToUTF8().data(), target.ToUTF8().data(), ec);
                if (ec) {
                    wxMessageBox(
                        "Rename failed: " + wxString::FromUTF8(ec.message()),
                        "TreeMk");
                }
                rebuildTree();
            }
            break;
        case 2: {
            const bool confirm = m_ctx.settings().get(
                std::string(treemk::core::settings::confirmDelete),
                treemk::core::settings::defConfirmDelete);
            if (confirm && wxMessageBox(
                              "Delete " + wxFileName(path).GetFullName() +
                                  "?",
                              "TreeMk", wxYES_NO | wxICON_WARNING) != wxYES) {
                return;
            }
            std::error_code ec;
            fs::remove(path.ToUTF8().data(), ec);
            rebuildTree();
            break;
        }
        case 3:
            wxLaunchDefaultApplication(path);
            break;
        case 4:
            m_showHidden = !m_showHidden;
            rebuildTree();
            break;
        case 5:
            if (!treemk::ui::revealInFileManager(path)) {
                wxMessageBox("Could not reveal in file manager", "TreeMk");
            }
            break;
        default:
            break;
    }
}

// ---------- recursive fuzzy filter ----------

void FileTreePanel::collectInto(const wxString& dir, int depth,
                                std::vector<wxString>& out) const {
    if (depth > kMaxBuildDepth + 2) {
        return;
    }
    wxDir d(dir);
    if (!d.IsOpened()) {
        return;
    }
    wxString name;
    if (d.GetFirst(&name, "*", wxDIR_DIRS)) {
        do {
            if (!hidden(name)) {
                collectInto(wxFileName(dir, name).GetFullPath(), depth + 1,
                            out);
            }
        } while (d.GetNext(&name));
    }
    if (d.GetFirst(&name, "*", wxDIR_FILES)) {
        do {
            if (!hidden(name)) {
                out.push_back(wxFileName(dir, name).GetFullPath());
            }
        } while (d.GetNext(&name));
    }
}

std::vector<wxString> FileTreePanel::findFiles(std::string_view query,
                                               std::size_t limit) const {
    std::vector<wxString> paths;
    if (m_root.empty() || !wxFileName::DirExists(m_root)) {
        return paths;
    }
    collectInto(m_root, 0, paths);
    std::vector<std::string> stdpaths;
    stdpaths.reserve(paths.size());
    for (const wxString& p : paths) {
        stdpaths.push_back(p.ToUTF8().data());
    }
    auto hits = treemk::core::fuzzyFilter(stdpaths, std::string(query),
                                          limit);
    std::vector<wxString> out;
    for (const std::string& h : hits) {
        out.push_back(wxString::FromUTF8(h));
    }
    return out;
}

void FileTreePanel::applyFilter(const wxString& query) {
    m_tree->DeleteAllItems();
    m_rows.clear();
    if (query.empty()) {
        rebuildTree();
        return;
    }
    m_filterMode = true;
    std::vector<wxString> paths;
    if (wxFileName::DirExists(m_root)) {
        collectInto(m_root, 0, paths);
    }
    std::vector<std::string> stdpaths;
    stdpaths.reserve(paths.size());
    for (const wxString& p : paths) {
        stdpaths.push_back(p.ToUTF8().data());
    }
    auto hits = treemk::core::fuzzyFilter(stdpaths, query.ToUTF8().data(), 500);
    for (const std::string& h : hits) {
        const wxString full = wxString::FromUTF8(h);
        wxFileName rel(full);
        rel.MakeRelativeTo(m_root);
        const wxString relPath = rel.GetFullPath();
        const wxTreeListItem node = m_tree->AppendItem(
            m_tree->GetRootItem(),
            wxFileName(full).GetFullName() + "  [" + relPath + "]");
        m_rows[key(node)] = {full, false};
    }
}

void FileTreePanel::onFilterText(wxCommandEvent&) {
    applyFilter(m_filter->GetValue());
}

void FileTreePanel::onFilterChar(wxKeyEvent& event) {
    if (event.GetKeyCode() == WXK_ESCAPE) {
        m_filter->Clear();
        applyFilter("");
        m_tree->SetFocus();
        return;
    }
    event.Skip();
}

// ---------- watcher ----------

void FileTreePanel::noteSelfWrite(const wxString&) {
    // The coalesced rebuild always reflects on-disk truth; the 500 ms timer
    // bounds churn from self-writes.
}

void FileTreePanel::onWatcherEvent(wxFileSystemWatcherEvent&) {
    if (!m_coalesce.IsRunning()) {
        m_coalesce.StartOnce(500);
    }
}

void FileTreePanel::onWatcherTimer(wxTimerEvent&) {
    if (m_filterMode) {
        applyFilter(m_filter->GetValue());
    } else {
        rebuildTree();
    }
}

}  // namespace treemk::ui
