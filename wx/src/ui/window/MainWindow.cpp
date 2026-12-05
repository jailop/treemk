#include "ui/window/MainWindow.hpp"

#include <wx/aboutdlg.h>
#include <wx/aui/aui.h>
#include <wx/config.h>
#include <wx/dir.h>
#include <wx/choicdlg.h>
#include <wx/filedlg.h>
#include <wx/fswatcher.h>
#include <filesystem>
#include <cstdio>
#include <unistd.h>
#include <wx/regex.h>
#include <wx/stdpaths.h>

#include "app/AppContext.hpp"
#include "app/Settings.hpp"
#include "ui/tree/FileTreePanel.hpp"
#include "treemk/datetime.hpp"
#include "ui/net/Proc.hpp"
#include "ui/panels/OutlinePanel.hpp"
#include "ui/panels/BacklinksPanel.hpp"
#include "ui/panels/HistoryPanel.hpp"
#include "treemk/markdown.hpp"
#include "ui/dialogs/AiDialog.hpp"
#include "ui/dialogs/AiSettingsDialog.hpp"
#include "ui/dialogs/FormulaDialog.hpp"
#include "ui/dialogs/HelpDialog.hpp"
#include "ui/dialogs/ShortcutsDialog.hpp"
#include "ui/dialogs/SettingsDialog.hpp"
#include "treemk/export.hpp"
#include "treemk/prerender.hpp"
#include "treemk/settings.hpp"
#include "treemk/fileutils.hpp"
#include "ui/FmReveal.hpp"
#include "treemk/links.hpp"
#include "treemk/search.hpp"
#include "treemk/markdown.hpp"

namespace treemk::ui {
namespace fs = std::filesystem;
namespace {

wxAuiNotebook* g_book = nullptr;

std::string toStd(const wxString& s) {
    return s.ToUTF8().data();
}

long long fileMTime(const wxString& path) {
    const wxDateTime dt = wxFileName(path).GetModificationTime();
    return dt.IsValid() ? static_cast<long long>(dt.GetTicks()) : 0;
}

}  // namespace

MainWindow::MainWindow(treemk::app::AppContext& ctx)
    : wxFrame(nullptr, wxID_ANY, "TreeMk", wxDefaultPosition, {1100, 720}),
      m_ctx(ctx) {
    m_aui.SetManagedWindow(this);
    wxMenuBar* bar = new wxMenuBar();
    wxMenu* file = new wxMenu();
    file->Append(wxID_NEW, "&New\tCtrl-N");
    file->Append(wxID_OPEN, "&Open...\tCtrl-O");
    file->AppendSeparator();
    file->Append(wxID_SAVE, "&Save\tCtrl-S");
    file->Append(wxID_SAVEAS, "Save &As...\tCtrl-Shift-S");
    file->AppendSeparator();
    file->Append(wxID_OPEN + 10, "Open Folder...\tCtrl-Shift-O");
    file->Append(wxID_OPEN + 11, "Quick Open...\tCtrl-P");
    file->Append(wxID_OPEN + 12, "Reveal in File Manager");
    file->AppendSeparator();
    m_history.UseMenu(file);
    m_history.AddFilesToMenu();
    file->AppendSeparator();
    file->Append(wxID_BACKWARD, "&Back\tAlt-Left");
    file->Append(wxID_FORWARD, "&Forward\tAlt-Right");
    file->AppendSeparator();
    m_recentFoldersMenu = new wxMenu();
    file->AppendSubMenu(m_recentFoldersMenu, "Recent &Folders");
    file->AppendSeparator();
    file->Append(wxID_EXIT, "&Quit\tCtrl-Q");
    bar->Append(file, "&File");
    wxMenu* edit = new wxMenu();
    edit->Append(wxID_FIND, "&Find\tCtrl-F");
    edit->Append(wxID_REPLACE, "Find &Previous\tCtrl-Shift-F");
    edit->Append(wxID_PREFERENCES, "Find &Next\tCtrl-G");
    edit->AppendSeparator();
    edit->Append(wxID_FIND + 10, "Search in Workspace...\tCtrl-Shift-H");
    edit->AppendSeparator();
    edit->Append(wxID_PREFERENCES + 17, "Break Long Lines\tCtrl-Shift-B");
    edit->Append(wxID_PREFERENCES + 18, "Join Lines\tCtrl-Shift-J");
    edit->Append(wxID_PREFERENCES + 10, "Settings...\tCtrl-Comma");
    wxMenu* insert = new wxMenu();
    insert->Append(wxID_PREFERENCES + 11, "Formula / Diagram...\tCtrl-M");
    insert->Append(wxID_PREFERENCES + 13, "Date\tCtrl-D");
    insert->Append(wxID_PREFERENCES + 14, "Time\tCtrl-T");
    insert->Append(wxID_PREFERENCES + 15, "Word Count");
    bar->Append(insert, "&Insert");
    bar->Append(edit, "&Edit");
    wxMenu* view = new wxMenu();
    view->Append(wxID_PREFERENCES + 2, "&Side Panel\tF9");
    view->Append(wxID_PREFERENCES + 19, "Focus Mode\tF11");
    wxMenu* theme = new wxMenu();
    theme->AppendRadioItem(wxID_PREFERENCES + 3, "Theme: System");
    theme->AppendRadioItem(wxID_PREFERENCES + 4, "Theme: Light");
    theme->AppendRadioItem(wxID_PREFERENCES + 5, "Theme: Dark");
    theme->AppendRadioItem(wxID_PREFERENCES + 6, "Theme: Sepia");
    view->AppendSubMenu(theme, "Appearance");
    bar->Append(view, "&View");
    wxMenu* exportM = new wxMenu();
    exportM->Append(wxID_SAVE + 1, "Export H&TML...");
    exportM->Append(wxID_SAVE + 2, "Export &PDF...");
    exportM->Append(wxID_SAVE + 3, "Export &Word (docx)...");
    exportM->Append(wxID_SAVE + 4, "Export &Text...");
    bar->Append(exportM, "E&xport");
    wxMenu* tools = new wxMenu();
    tools->Append(wxID_PREFERENCES + 12, "AI Assistant...\tCtrl-Shift-A");
    tools->Append(wxID_PREFERENCES + 20, "AI Providers & Prompts...");
    bar->Append(tools, "&Tools");
    wxMenu* help = new wxMenu();
    help->Append(wxID_HELP, "&Help\tF1");
    help->Append(wxID_PREFERENCES + 16, "Keyboard Shortcuts...");
    help->Append(wxID_ABOUT, "&About");
    bar->Append(help, "&Help");
    SetMenuBar(bar);
    CreateStatusBar(1);

    m_notebook = new wxAuiNotebook(
        this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
        wxAUI_NB_TOP | wxAUI_NB_TAB_MOVE | wxAUI_NB_CLOSE_ON_ACTIVE_TAB |
            wxAUI_NB_SCROLL_BUTTONS | wxAUI_NB_TAB_EXTERNAL_MOVE);
    g_book = m_notebook;

    // One docked side panel hosting Workspace / Outline / Backlinks /
    // History as tabs.
    m_side = new wxNotebook(this, wxID_ANY);
    m_tree = new FileTreePanel(m_side, m_ctx);
    m_tree->Bind(TREEMK_EVT_TREE_OPEN, &MainWindow::onTreeOpen, this);
    m_outline = new OutlinePanel(m_side);
    m_outline->Bind(TREEMK_EVT_OUTLINE_JUMP, &MainWindow::onOutlineJump, this);
    m_backlinks = new BacklinksPanel(m_side);
    m_backlinks->Bind(wxEVT_COMMAND_MENU_SELECTED,
                      &MainWindow::onBacklinkActivate, this);
    m_hist = new HistoryPanel(m_side);
    m_hist->Bind(wxEVT_COMMAND_MENU_SELECTED,
                 &MainWindow::onHistoryActivate, this);
    m_side->AddPage(m_tree, "Workspace", false);
    m_side->AddPage(m_outline, "Outline", false);
    m_side->AddPage(m_backlinks, "Backlinks", false);
    m_side->AddPage(m_hist, "History", false);
    m_aui.AddPane(m_notebook, wxAuiPaneInfo().CenterPane());
    m_aui.AddPane(m_side, wxAuiPaneInfo()
                             .Right()
                             .Caption("Panels")
                             .CloseButton()
                             .BestSize({300, -1})
                             .MinSize({200, 150})
                             .Layer(1));
    m_aui.Update();

    Bind(wxEVT_MENU, &MainWindow::onNew, this, wxID_NEW);
    Bind(wxEVT_MENU, &MainWindow::onOpen, this, wxID_OPEN);
    Bind(wxEVT_MENU, &MainWindow::onOpenFolder, this, wxID_OPEN + 10);
    Bind(wxEVT_MENU, &MainWindow::onQuickOpen, this, wxID_OPEN + 11);
    Bind(wxEVT_MENU, &MainWindow::onBack, this, wxID_BACKWARD);
    Bind(wxEVT_MENU, &MainWindow::onForward, this, wxID_FORWARD);
    Bind(wxEVT_MENU, &MainWindow::onSave, this, wxID_SAVE);
    Bind(wxEVT_MENU, &MainWindow::onSaveAs, this, wxID_SAVEAS);
    Bind(wxEVT_MENU, &MainWindow::onQuit, this, wxID_EXIT);
    Bind(wxEVT_MENU, &MainWindow::onFind, this, wxID_FIND);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) {
        showFindBar();
        runFind(true);
        if (m_replaceEdit) {
            m_replaceEdit->SetFocus();
        }
    }, wxID_REPLACE);
    Bind(wxEVT_MENU, &MainWindow::onFindNext, this, wxID_PREFERENCES);
    Bind(wxEVT_MENU, &MainWindow::onSearchWorkspace, this, wxID_FIND + 10);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) {
        MarkdownView* view = active();
        if (view && !view->filePath().empty()) {
            if (!treemk::ui::revealInFileManager(view->filePath())) {
                wxMessageBox("Could not reveal in file manager", "TreeMk");
            }
        }
    }, wxID_OPEN + 12);
    Bind(wxEVT_MENU,
         [this](wxCommandEvent&) {
             MarkdownView* v = active();
             if (!v) {
                 return;
             }
             if (!m_ctx.settings().get(core::settings::lineBreakEnabled,
                                       core::settings::defLineBreakEnabled)) {
                 SetStatusText("Line breaking disabled "
                               "(editor/lineBreakEnabled)", 2);
                 return;
             }
             v->breakLines(m_ctx.settings().get(
                 core::settings::lineBreakColumns,
                 core::settings::defLineBreakColumns));
         },
         wxID_PREFERENCES + 17);
    Bind(wxEVT_MENU,
         [this](wxCommandEvent&) {
             if (MarkdownView* v = active()) {
                 v->joinLines();
             }
         },
         wxID_PREFERENCES + 18);
    Bind(wxEVT_MENU, &MainWindow::onToggleOutline, this, wxID_PREFERENCES + 2);
    Bind(wxEVT_MENU, &MainWindow::onToggleFocusMode, this,
         wxID_PREFERENCES + 19);
    Bind(wxEVT_MENU, &MainWindow::onSettings, this, wxID_PREFERENCES + 10);
    Bind(wxEVT_MENU,
         [this](wxCommandEvent&) {
             if (MarkdownView* v = active()) {
                 FormulaDialog dlg(this, v);
                 dlg.ShowModal();
             }
         },
         wxID_PREFERENCES + 11);
    Bind(wxEVT_MENU,
         [this](wxCommandEvent&) {
             MarkdownView* v = active();
             if (!v) {
                 return;
             }
             const bool envAi = wxGetenv("PARVO_API_KEY") != nullptr &&
                                wxGetenv("PARVO_BASE_URL") != nullptr;
             if (!m_ctx.settings().get(core::settings::aiEnabled,
                                       core::settings::defAiEnabled) &&
                 !envAi) {
                 wxMessageBox(
                     "AI is disabled: set ai/enabled = 1 in "
                     "~/.config/TreeMk/treemk.conf, or export "
                     "PARVO_API_KEY/PARVO_BASE_URL.",
                     "AI Assistant");
                 return;
             }
             AiDialog dlg(this, v, m_ctx);
             dlg.ShowModal();
         },
         wxID_PREFERENCES + 12);
    Bind(wxEVT_MENU,
         [this](wxCommandEvent&) {
             AiSettingsDialog dlg(this, m_ctx);
             dlg.ShowModal();
         },
         wxID_PREFERENCES + 20);
    Bind(wxEVT_MENU,
         [this](wxCommandEvent&) {
             const wxString fmt = m_ctx.settings().get(
                 std::string(core::settings::lastDateFormat),
                 core::settings::defLastDateFormat);
             const wxString out = wxDateTime::Now().Format(
                 wxString::FromUTF8(core::dt::toStrftime(
                     std::string(fmt.ToUTF8().data(), fmt.length()))));
             if (MarkdownView* v = active()) {
                 v->insertText(out.ToUTF8().data());
                 v->SetFocus();
             }
         },
         wxID_PREFERENCES + 13);
    Bind(wxEVT_MENU,
         [this](wxCommandEvent&) {
             const wxString fmt = m_ctx.settings().get(
                 std::string(core::settings::lastTimeFormat),
                 core::settings::defLastTimeFormat);
             const wxString out = wxDateTime::Now().Format(
                 wxString::FromUTF8(core::dt::toStrftime(
                     std::string(fmt.ToUTF8().data(), fmt.length()))));
             if (MarkdownView* v = active()) {
                 v->insertText(out.ToUTF8().data());
                 v->SetFocus();
             }
         },
         wxID_PREFERENCES + 14);
    Bind(wxEVT_MENU,
         [this](wxCommandEvent&) {
             if (MarkdownView* v = active()) {
                 const auto c = v->counts();
                 SetStatusText(wxString::Format(
                                   "%d words, %d chars, %d lines", c.words,
                                   c.chars, c.lines),
                               5);
             }
         },
         wxID_PREFERENCES + 15);
    Bind(wxEVT_MENU, &MainWindow::onExportHtml, this, wxID_SAVE + 1);
    Bind(wxEVT_MENU, &MainWindow::onExportPdf, this, wxID_SAVE + 2);
    Bind(wxEVT_MENU, &MainWindow::onExportDocx, this, wxID_SAVE + 3);
    Bind(wxEVT_MENU, &MainWindow::onExportTxt, this, wxID_SAVE + 4);
    Bind(wxEVT_MENU, &MainWindow::onThemeChoice, this, wxID_PREFERENCES + 3,
         wxID_PREFERENCES + 6);
    Bind(wxEVT_MENU, &MainWindow::onRecent, this, wxID_FILE1, wxID_FILE9);
    Bind(wxEVT_MENU,
         [this](wxCommandEvent&) {
             const wxString dir = HelpDialog::helpDir();
             if (dir.empty()) {
                 SetStatusText("Help docs not found", 3);
                 return;
             }
             HelpDialog dlg(this, dir);
             dlg.ShowModal();
         },
         wxID_HELP);
    Bind(wxEVT_MENU,
         [this](wxCommandEvent&) {
             ShortcutsDialog dlg(this);
             dlg.ShowModal();
         },
         wxID_PREFERENCES + 16);
    Bind(wxEVT_MENU,
         [this](wxCommandEvent&) {
             wxAboutDialogInfo info;
             info.SetName("TreeMk");
             info.SetVersion(TREEMK_VERSION);
             info.SetDescription("Markdown editor (wxWidgets)");
             wxAboutBox(info);
         },
         wxID_ABOUT);
    Bind(wxEVT_SIZE, [this](wxSizeEvent& e) {
        if (m_findBar && m_findBar->IsShown()) {
            const wxSize sz = GetClientSize();
            m_findBar->SetSize(0, sz.y - 36, sz.x, 36);
        }
        e.Skip();
    });
    Bind(wxEVT_AUINOTEBOOK_PAGE_CLOSE, &MainWindow::onCloseBook, this);
    Bind(wxEVT_AUINOTEBOOK_PAGE_CHANGED, &MainWindow::onPageChanged, this);
    Bind(wxEVT_CLOSE_WINDOW,
         [this](wxCloseEvent& event) {
             for (size_t i = 0; i < m_notebook->GetPageCount(); ++i) {
                 MarkdownView* v = static_cast<MarkdownView*>(
                     m_notebook->GetPage(i));
                 if (v && v->isModified() && !confirmDiscard(v)) {
                     event.Veto();
                     return;
                 }
             }
             m_quitting = true;
             saveSession();
             m_history.Save(*wxConfigBase::Get());
             event.Skip();
         });

    m_history.Load(*wxConfigBase::Get());
    Bind(wxEVT_TIMER, &MainWindow::checkExternalChanges, this);
    m_pollTimer.SetOwner(this, 1);
    m_pollTimer.Start(2000);

    // Pre-render pipeline locations (S5). Cache under the config dir; tools
    // found via env / baked-in source path / next to the executable.
    wxString cfgBase = wxGetenv("XDG_CONFIG_HOME")
                           ? wxString(wxGetenv("XDG_CONFIG_HOME"))
                           : wxGetHomeDir() + "/.config";
    m_prerenderCache = cfgBase + "/TreeMk/prerender";
    wxFileName::Mkdir(m_prerenderCache, 0755, wxPATH_MKDIR_FULL);
    if (auto dir = core::prerender::findToolDir(
            wxTheApp ? wxString(wxTheApp->argv[0]).ToUTF8().data()
                     : std::string_view{},
            TREEMK_PRERENDER_DIR)) {
        m_prerenderTools = wxString::FromUTF8(*dir);
    }
    wxString lastFolder = m_ctx.settings().get(
        std::string(core::settings::recentFolders) + "/last",
        std::string_view{});
    if (!lastFolder.empty() && wxFileName::DirExists(lastFolder)) {
        m_tree->setRoot(lastFolder);
        trainWorkspace();
        buildBacklinkIndex();
        refreshBacklinks();
    }
    rebuildRecentFoldersMenu();
    restoreSession();
    if (m_notebook->GetPageCount() == 0) {
        newTab();
    }
    if (m_ctx.settings().get(core::settings::focusMode,
                             core::settings::defFocusMode)) {
        m_sideShownBeforeFocus = true;
        setFocusMode(true);
    }
    updateTitle();
}

treemk::ui::ThemeTokens MainWindow::themeTokens() const {
    const wxString mode = m_ctx.settings().get(
        core::settings::appTheme, core::settings::defAppTheme);
    if (mode == "dark") {
        return ThemeTokens::dark();
    }
    if (mode == "sepia") {
        return ThemeTokens::sepia();
    }
    if (mode == "system") {
        return wxSystemSettings::GetAppearance().IsDark()
                   ? ThemeTokens::dark()
                   : ThemeTokens::light();
    }
    return ThemeTokens::light();
}

MarkdownView* MainWindow::active() const {
    return static_cast<MarkdownView*>(m_notebook->GetCurrentPage());
}

void MainWindow::newTab() {
    MarkdownView* view = new MarkdownView(m_notebook, themeTokens());
    applyOptions(view);
    view->Bind(TREEMK_EVT_EDIT,
               [this, view](wxCommandEvent&) { markDirty(view); });
    bindLinkEvents(view);
    m_notebook->AddPage(view, "Untitled", true);
}

void MainWindow::markDirty(MarkdownView* view) {
    refreshTabTitle(view);
    updateTitle();
    if (view == active()) {
        refreshOutline();
    }
    // Word-prediction corpus: current doc on every edit is cheap for typical
    // notes; the workspace corpus trains on folder open (see trainWorkspace).
    if (m_ctx.settings().get(core::settings::enableWordPrediction,
                             core::settings::defEnableWordPrediction)) {
        m_ctx.predictor().train(view->text());
    }
}

void MainWindow::refreshTabTitle(MarkdownView* view) {
    const size_t page = m_notebook->GetPageIndex(view);
    if (page == wxNOT_FOUND) {
        return;
    }
    wxString title = view->filePath().empty()
                         ? "Untitled"
                         : wxFileName(view->filePath()).GetFullName();
    if (view->isModified()) {
        title += " *";
    }
    m_notebook->SetPageText(page, title);
}

void MainWindow::updateTitle() {
    MarkdownView* view = active();
    if (!view) {
        SetTitle("TreeMk");
        return;
    }
    SetTitle((view->filePath().empty() ? "Untitled" : view->filePath()) +
             (view->isModified() ? " *" : "") + " — TreeMk");
}

void MainWindow::rebuildRecentFoldersMenu() {
    if (!m_recentFoldersMenu) {
        return;
    }
    while (m_recentFoldersMenu->GetMenuItemCount() > 0) {
        wxMenuItem* old = m_recentFoldersMenu->FindItemByPosition(0);
        m_recentFoldersMenu->Delete(old);
    }
    const wxString list = m_ctx.settings().get(
        std::string(core::settings::recentFolders), std::string_view{});
    int id = wxID_OPEN + 20;
    if (list.empty()) {
        wxMenuItem* empty =
            m_recentFoldersMenu->Append(id, "(empty)");
        empty->Enable(false);
        return;
    }
    for (const wxString& f : wxSplit(list, '|')) {
        if (!f.empty()) {
            m_recentFoldersMenu->Append(id++, f);
        }
    }
    Bind(wxEVT_MENU, &MainWindow::onRecentFolder, this, wxID_OPEN + 20,
         id - 1);
}

void MainWindow::onRecentFolder(wxCommandEvent& event) {
    if (!m_recentFoldersMenu) {
        return;
    }
    wxMenuItem* item = m_recentFoldersMenu->FindItem(event.GetId());
    if (!item || !item->IsEnabled()) {
        return;
    }
    const wxString path = item->GetItemLabelText();
    if (wxFileName::DirExists(path)) {
        m_tree->setRoot(path);
    } else {
        SetStatusText("Folder not found: " + path, 3);
    }
}

void MainWindow::pushHistory(MarkdownView* view, const wxString& path) {
    if (m_navigating || path.empty()) {
        return;
    }
    m_nav[view->GetId()].push(path.ToUTF8().data());
    refreshHistory();
}

bool MainWindow::openInActiveTab(const wxString& path) {
    MarkdownView* view = active();
    if (!view) {
        return false;
    }
    bool bom = false;
    std::string err;
    auto content = core::readTextFile(toStd(path), &bom, &err);
    if (!content.has_value()) {
        wxMessageBox("Cannot open file: " + path + "\n" +
                         wxString::FromUTF8(err),
                     "TreeMk", wxOK | wxICON_ERROR);
        return false;
    }
    view->loadText(*content, bom);
    view->setFilePath(path);
    m_externalMTime[view->GetId()] = fileMTime(path);
    const size_t page = m_notebook->GetPageIndex(view);
    if (page != wxNOT_FOUND) {
        m_notebook->SetPageText(page, wxFileName(path).GetFullName());
    }
    updateTitle();
    return true;
}

void MainWindow::navigate(bool backwards) {
    MarkdownView* view = active();
    if (!view) {
        return;
    }
    auto& hist = m_nav[view->GetId()];
    auto target = backwards ? hist.peekBack() : hist.peekForward();
    if (!target.has_value()) {
        return;
    }
    if (view->isModified() && !confirmDiscard(view)) {
        return;
    }
    m_navigating = true;
    const bool ok = openInActiveTab(wxString::FromUTF8(*target));
    if (ok) {
        if (backwards) {
            hist.back();
        } else {
            hist.forward();
        }
        refreshHistory();
    }
    m_navigating = false;
}

void MainWindow::onBack(wxCommandEvent&) {
    navigate(true);
}

void MainWindow::onForward(wxCommandEvent&) {
    navigate(false);
}

void MainWindow::bindLinkEvents(MarkdownView* view) {
    view->Bind(TREEMK_EVT_LINK, [this, view](wxCommandEvent& ev) {
        onLink(view, ev.GetString(), ev.GetInt());
    });
}

void MainWindow::onLink(MarkdownView* view, const wxString& rawTarget,
                        int kind) {
    namespace L = core::links;
    const std::string current = toStd(view->filePath());
    core::links::ResolveOptions ropts;
    ropts.searchDepth = m_ctx.settings().get(core::settings::linkSearchDepth,
                                             core::settings::defLinkSearchDepth);
    ropts.enforceHomeBoundary = true;
    ropts.homeDir = wxGetHomeDir().ToUTF8().data();

    auto hit = static_cast<core::LinkAtPos::Kind>(kind);
    if (hit == core::LinkAtPos::Kind::External) {
        if (!wxLaunchDefaultBrowser(rawTarget)) {
            SetStatusText("Cannot open browser for " + rawTarget, 3);
        }
        return;
    }
    if (current.empty()) {
        SetStatusText("Save the document before following links", 3);
        return;
    }

    std::string target = rawTarget.ToUTF8().data();
    if (!target.empty() && target[0] == '!') {
        target.erase(0, 1);  // inclusion marker: edit the included file
    }

    const auto anchor = L::parseLinkTarget(target);
    const std::string filePart = anchor.file.empty() && !anchor.internalOnly
                                     ? target
                                     : anchor.file;

    std::optional<std::string> resolved =
        hit == core::LinkAtPos::Kind::Wiki
            ? L::resolveWikiTarget(target, current, ropts)
            : L::resolveRelativeFirst(target, current, ropts);

    if (resolved.has_value()) {
        openFile(wxString::FromUTF8(*resolved));
        if (!anchor.anchor.empty() && active()) {
            active()->jumpToHeading(anchor.anchor);
        }
        return;
    }

    if (hit == core::LinkAtPos::Kind::Image) {
        SetStatusText("Image not found: " + rawTarget, 3);
        return;
    }

    // create-on-missing (links.md §4)
    fs::path currentPath(current);
    std::string createPath =
        (currentPath.parent_path() /
         (filePart.empty() ? target : filePart))
            .lexically_normal()
            .string();
    if (fs::path(createPath).extension().empty()) {
        createPath += ".md";
    }
    const wxString shown = wxString::FromUTF8(createPath);
    if (wxMessageBox("The file " + wxFileName(createPath).GetFullName() +
                         " does not exist. Create it?",
                     "Create File", wxYES_NO | wxICON_QUESTION) != wxYES) {
        return;
    }
    auto r = core::createFileWithDirectories(
        createPath, L::initialFileContent(target, createPath));
    if (!r.success) {
        SetStatusText(wxString::FromUTF8(r.error), 3);
        return;
    }
    openFile(shown);
    if (!anchor.anchor.empty() && active()) {
        active()->jumpToHeading(anchor.anchor);
    }
}

void MainWindow::applyOptions(MarkdownView* view) {
    view->setPrerenderPaths(m_prerenderCache, m_prerenderTools);
    auto& st = m_ctx.settings();
    view->setOptions(st.get(core::settings::autoIndent,
                           core::settings::defAutoIndent),
                     st.get(core::settings::autoCloseBrackets,
                            core::settings::defAutoCloseBrackets));
    const wxString face =
        st.get(core::settings::font, std::string_view{});
    view->setPredictor(&m_ctx.predictor(),
                       st.get(core::settings::enableWordPrediction,
                              core::settings::defEnableWordPrediction));
    const int size = st.get(core::settings::fontSize,
                            core::settings::defFontSize);
    ThemeTokens t = themeTokens();
    view->setFonts(ThemeTokens::makeBody(size, face), [&] {
        wxFont mono = t.monoFont;
        mono.SetPointSize(std::max(6, size));
        return mono;
    }());
}

void MainWindow::onToggleOutline(wxCommandEvent&) {
    if (!m_side) {
        return;
    }
    wxAuiPaneInfo& pane = m_aui.GetPane(m_side);
    pane.Show(!pane.IsShown());
    m_aui.Update();
}

void MainWindow::onToggleFocusMode(wxCommandEvent&) {
    setFocusMode(!m_focusMode);
    m_ctx.settings().set(core::settings::focusMode, m_focusMode);
}

// Hide chrome (menu bar, status bar, side panels) so only the editor shows.
// Remember whether the side pane was visible so exiting restores it.
void MainWindow::setFocusMode(bool on) {
    if (on == m_focusMode) {
        return;
    }
    m_focusMode = on;
    if (on) {
        m_sideShownBeforeFocus =
            m_side && m_aui.GetPane(m_side).IsShown();
        if (wxMenuBar* mb = GetMenuBar()) {
            mb->Show(false);
        }
        if (wxStatusBar* sb = GetStatusBar()) {
            sb->Show(false);
        }
        if (m_side) {
            m_aui.GetPane(m_side).Hide();
        }
        m_aui.Update();
    } else {
        if (wxMenuBar* mb = GetMenuBar()) {
            mb->Show(true);
        }
        if (wxStatusBar* sb = GetStatusBar()) {
            sb->Show(true);
        }
        if (m_side && m_sideShownBeforeFocus) {
            m_aui.GetPane(m_side).Show();
        }
        m_aui.Update();
    }
    if (MarkdownView* v = active()) {
        v->SetFocus();
    }
}

void MainWindow::onTreeOpen(wxCommandEvent& event) {
    openFile(event.GetString());
}

void MainWindow::onThemeChoice(wxCommandEvent& event) {
    const char* mode =
        event.GetId() == wxID_PREFERENCES + 3 ? "system"
        : event.GetId() == wxID_PREFERENCES + 4 ? "light"
        : event.GetId() == wxID_PREFERENCES + 5 ? "dark"
                                                : "sepia";
    m_ctx.settings().set(std::string(core::settings::appTheme), mode);
    m_ctx.settings().flush();
    const ThemeTokens tokens = themeTokens();
    for (size_t i = 0; i < m_notebook->GetPageCount(); ++i) {
        MarkdownView* v = static_cast<MarkdownView*>(m_notebook->GetPage(i));
        if (v) {
            v->setTheme(tokens);
        }
    }
    SetBackgroundColour(tokens.background);
    if (m_outline) {
        m_outline->refreshFromView();
    }
}

void MainWindow::buildBacklinkIndex() {
    std::map<std::string, std::vector<std::string>> forward;
    if (!m_tree || m_tree->root().empty()) {
        m_backlinkIndex.build(forward);
        return;
    }
    std::error_code ec;
    int count = 0;
    for (fs::recursive_directory_iterator
             it(m_tree->root().ToUTF8().data(),
                fs::directory_options::skip_permission_denied, ec),
             end;
         !ec && it != end && count < 5000; it.increment(ec)) {
        if (!it->is_regular_file(ec)) {
            continue;
        }
        const std::string p = it->path().string();
        if (!core::isMarkdownFile(p)) {
            continue;
        }
        auto text = core::readTextFile(p);
        if (!text.has_value()) {
            continue;
        }
        std::vector<std::string> targets;
        for (const auto& w : core::parseWikiLinks(*text)) {
            targets.push_back(w.target);
        }
        for (const auto& ml : core::parseMarkdownLinks(*text)) {
            if (!core::isExternalUrl(ml.url) && !ml.isImage) {
                targets.push_back(ml.url);
            }
        }
        forward[p] = std::move(targets);
        ++count;
    }
    m_backlinkIndex.build(forward);
}

void MainWindow::refreshBacklinks() {
    if (!m_backlinks) {
        return;
    }
    MarkdownView* v = active();
    if (v && !v->filePath().empty()) {
        m_backlinks->showFor(v->filePath(), m_backlinkIndex);
    } else {
        m_backlinks->clear();
    }
}

void MainWindow::onBacklinkActivate(wxCommandEvent& event) {
    if (event.GetString().empty()) {
        return;
    }
    openFile(event.GetString());
}

void MainWindow::refreshHistory() {
    if (!m_hist) {
        return;
    }
    MarkdownView* view = active();
    if (!view) {
        m_hist->clear();
        return;
    }
    auto it = m_nav.find(view->GetId());
    if (it == m_nav.end()) {
        m_hist->clear();
        return;
    }
    m_hist->showFor(it->second);
}

// History-panel activation: jump the current tab's cursor to the chosen
// absolute index and open that entry in place. Uses openInActiveTab + an
// explicit cursor move (jumpTo) so forward entries past the cursor stay
// reachable — unlike Back/Forward which step by one.
void MainWindow::onHistoryActivate(wxCommandEvent& event) {
    if (event.GetString().empty()) {
        return;
    }
    MarkdownView* view = active();
    if (!view) {
        return;
    }
    auto it = m_nav.find(view->GetId());
    if (it == m_nav.end()) {
        return;
    }
    const std::size_t idx =
        event.GetInt() < 0 ? 0 : static_cast<std::size_t>(event.GetInt());
    if (!it->second.peekAt(idx).has_value()) {
        return;
    }
    if (view->isModified() && !confirmDiscard(view)) {
        refreshHistory();  // restore cursor marker after cancel
        return;
    }
    m_navigating = true;
    const bool ok = openInActiveTab(event.GetString());
    m_navigating = false;
    if (ok) {
        it->second.jumpTo(idx);
        refreshHistory();
    }
}

bool MainWindow::mermaidFilterAvailable() {
    if (m_mermaidFilter >= 0) {
        return m_mermaidFilter == 1;
    }
    m_mermaidFilter = 0;
    for (const wxString& dir :
         wxSplit(wxGetenv("PATH") ? wxGetenv("PATH") : "", ':')) {
        if (!dir.empty() && wxFileName(dir + "/mermaid-filter").FileExists()) {
            m_mermaidFilter = 1;
            break;
        }
    }
    return m_mermaidFilter == 1;
}

void MainWindow::onExportHtml(wxCommandEvent& e) { startExport(".html", 0); }
void MainWindow::onExportPdf(wxCommandEvent& e) { startExport(".pdf", 1); }
void MainWindow::onExportDocx(wxCommandEvent& e) { startExport(".docx", 2); }
void MainWindow::onExportTxt(wxCommandEvent& e) { startExport(".txt", 3); }

void MainWindow::startExport(const wxString& outExt, int kind) {
    MarkdownView* view = active();
    if (!view || *m_exportingFlag) {
        return;
    }
    if (view->filePath().empty() || view->isModified()) {
        if (!saveView(view, false)) {
            SetStatusText("Please save the document before exporting.", 4);
            return;
        }
    }
    const std::string in = view->filePath().ToUTF8().data();
    wxFileDialog dlg(this, "Export to " + outExt,
                     wxFileName(view->filePath()).GetPath(),
                     wxFileName(view->filePath()).GetName() + outExt,
                     "Files (*" + outExt + ")|*" + outExt,
                     wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dlg.ShowModal() == wxID_CANCEL) {
        return;
    }
    const std::string out = dlg.GetPath().ToUTF8().data();

    if (kind == 3) {  // TXT: buffer directly (specs/export.md §2)
        auto r = core::writeTextFile(out, view->text());
        SetStatusText(r.success ? "Exported to plain text: " +
                                      wxString::FromUTF8(out)
                                : wxString::FromUTF8(r.error),
                      4);
        return;
    }
    core::exportpipeline::ExportArgs a =
        kind == 0 ? core::exportpipeline::htmlArgs(in, out,
                                                   mermaidFilterAvailable())
        : kind == 1 ? core::exportpipeline::pdfArgs(in, out,
                                                    mermaidFilterAvailable())
                    : core::exportpipeline::docxArgs(in, out,
                                                     mermaidFilterAvailable());
    *m_exportingFlag = true;
    SetStatusText("Exporting...");
    const wxString label = kind == 0 ? "HTML" : kind == 1 ? "PDF" : "Word";
    wxWindow* win = this;
    runProc(a.argv, wxFileName::DirName(wxString::FromUTF8(in)).GetPath().ToUTF8().data(),
            a.timeoutSec,
            [win, label, out, flag = m_exportingFlag](ProcResult res) {
                win->CallAfter([win, label, out, res, flag]() {
                    MainWindow* mw = static_cast<MainWindow*>(win);
                    *flag = false;
                    if (res.timedOut) {
                        wxMessageBox("Pandoc process timed out.",
                                     "Export Failed");
                    } else if (res.code != 0) {
                        wxMessageBox(
                            "Failed to export to " + label +
                                ".\nError: " + wxString::FromUTF8(res.err),
                            "Export Failed");
                    } else {
                        mw->SetStatusText(
                            "Exported to " + label + ": " +
                                wxString::FromUTF8(out),
                            4);
                    }
                });
            });
}

void MainWindow::trainWorkspace() {
    if (!m_ctx.settings().get(core::settings::enableWordPrediction,
                              core::settings::defEnableWordPrediction) ||
        !m_tree || m_tree->root().empty()) {
        return;
    }
    // Corpus: markdown files under the workspace (bounded), excluding the
    // currently open docs' unsaved state (they retrain on edit).
    std::string corpus;
    std::error_code ec;
    int count = 0;
    for (fs::recursive_directory_iterator
             it(m_tree->root().ToUTF8().data(),
                fs::directory_options::skip_permission_denied, ec),
             end;
         !ec && it != end && count < 500; it.increment(ec)) {
        if (!it->is_regular_file(ec)) {
            continue;
        }
        const std::string p = it->path().string();
        if (!core::isMarkdownFile(p)) {
            continue;
        }
        if (auto text = core::readTextFile(p)) {
            corpus += *text;
            corpus += ' ';
        }
        ++count;
        if (corpus.size() > (8u << 20)) {
            break;  // 8 MB cap
        }
    }
    m_ctx.predictor().train(corpus);
}

void MainWindow::onSettings(wxCommandEvent&) {
    SettingsDialog dlg(this, m_ctx);
    if (dlg.ShowModal() != wxID_OK) {
        return;
    }
    for (size_t i = 0; i < m_notebook->GetPageCount(); ++i) {
        MarkdownView* v = static_cast<MarkdownView*>(m_notebook->GetPage(i));
        if (v) {
            applyOptions(v);
        }
    }
    if (dlg.themeOrFontChanged()) {
        const ThemeTokens tokens = themeTokens();
        for (size_t i = 0; i < m_notebook->GetPageCount(); ++i) {
            MarkdownView* v =
                static_cast<MarkdownView*>(m_notebook->GetPage(i));
            if (v) {
                v->setTheme(tokens);
                applyOptions(v);
            }
        }
        if (m_outline) {
            m_outline->refreshFromView();
        }
    } else {
        for (size_t i = 0; i < m_notebook->GetPageCount(); ++i) {
            MarkdownView* v =
                static_cast<MarkdownView*>(m_notebook->GetPage(i));
            if (v) {
                applyOptions(v);
            }
        }
    }
}

void MainWindow::refreshOutline() {
    if (m_outline) {
        m_outline->setView(active());
    }
}

void MainWindow::onOutlineJump(wxCommandEvent& event) {
    MarkdownView* view = active();
    if (view) {
        view->gotoLine(static_cast<std::size_t>(event.GetInt()));
        view->SetFocus();
    }
}

void MainWindow::onOpenFolder(wxCommandEvent&) {
    wxDirDialog dlg(this, "Open workspace folder",
                    m_tree ? m_tree->root() : wxGetHomeDir());
    if (dlg.ShowModal() == wxID_OK) {
        m_tree->setRoot(dlg.GetPath());
        trainWorkspace();
        buildBacklinkIndex();
        refreshBacklinks();
        auto& st = m_ctx.settings();
        st.set(std::string(core::settings::recentFolders) + "/last",
               dlg.GetPath().ToUTF8().data());
        wxString list = st.get(std::string(core::settings::recentFolders),
                               std::string_view{});
        wxArrayString items = list.empty()
                                  ? wxArrayString()
                                  : wxSplit(list, '|');
        items.Remove(dlg.GetPath());
        items.Insert(dlg.GetPath(), 0);
        while (items.size() > 8) {
            items.RemoveAt(items.size() - 1);
        }
        wxString joined;
        for (const wxString& f : items) {
            if (!joined.empty()) {
                joined += "|";
            }
            joined += f;
        }
        st.set(std::string(core::settings::recentFolders),
               joined.ToUTF8().data());
        st.flush();
        rebuildRecentFoldersMenu();
    }
}

void MainWindow::onQuickOpen(wxCommandEvent&) {
    if (!m_tree || m_tree->root().empty()) {
        SetStatusText("Open a folder first (File > Open Folder)", 3);
        return;
    }
    wxTextEntryDialog ask(this, "File name (fuzzy match):", "Quick Open");
    if (ask.ShowModal() != wxID_OK || ask.GetValue().empty()) {
        return;
    }
    auto hits = m_tree->findFiles(ask.GetValue().ToUTF8().data(), 30);
    if (hits.empty()) {
        SetStatusText("No matches", 3);
        return;
    }
    wxArrayString choices;
    for (const wxString& h : hits) {
        wxFileName fn(h);
        choices.Add(fn.GetFullName() + "  [" +
                    [&] { wxFileName r(h); r.MakeRelativeTo(m_tree->root());
                          return r.GetFullPath(); }() + "]");
    }
    wxSingleChoiceDialog pick(this, "Open file:", "Quick Open", choices);
    if (pick.ShowModal() == wxID_OK) {
        openFile(pick.GetStringSelection());
    }
}

void MainWindow::onPageChanged(wxAuiNotebookEvent&) {
    updateTitle();
    refreshOutline();
    refreshBacklinks();
    refreshHistory();
    // Re-apply the live find query to the newly active tab so match
    // highlighting does not go stale after a tab switch.
    if (m_findBar && m_findBar->IsShown() && !m_lastFind.empty()) {
        if (MarkdownView* view = active()) {
            view->setQuery(m_lastFind);
            if (m_findLabel) {
                m_findLabel->SetLabel(wxString::Format(
                    "%zu matches", view->matchCount()));
            }
        }
    }
}

void MainWindow::onCloseBook(wxAuiNotebookEvent& event) {
    MarkdownView* view = static_cast<MarkdownView*>(
        m_notebook->GetPage(event.GetSelection()));
    if (view && view->isModified() && !confirmDiscard(view)) {
        event.Veto();
        return;
    }
    m_externalMTime.erase(view->GetId());
    m_nav.erase(view->GetId());
    refreshHistory();
}

bool MainWindow::confirmDiscard(MarkdownView* view) {
    return wxMessageBox(
               "Discard unsaved changes in " +
                   (view->filePath().empty() ? wxString("Untitled")
                                             : view->filePath()) +
                   "?",
               "TreeMk", wxYES_NO | wxICON_QUESTION) == wxYES;
}

bool MainWindow::saveView(MarkdownView* view, bool forcePrompt) {
    wxString path = view->filePath();
    if (path.empty() || forcePrompt) {
        wxFileDialog dlg(this, "Save", wxFileName(path).GetPath(),
                         path.empty() ? "untitled.md" : wxFileName(path).GetFullName(),
                         "Markdown files (*.md)|*.md|All files (*.*)|*.*",
                         wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
        if (dlg.ShowModal() == wxID_CANCEL) {
            return false;
        }
        path = dlg.GetPath();
    }
    if (!view->saveFile(path)) {
        wxMessageBox("Cannot write file: " + path, "TreeMk",
                     wxOK | wxICON_ERROR);
        return false;
    }
    m_externalMTime[view->GetId()] = fileMTime(path);
    addRecent(path);
    refreshTabTitle(view);
    updateTitle();
    SetStatusText("Saved " + path, 3);
    return true;
}

void MainWindow::openFile(const wxString& path, bool newTab) {
    // Already open? focus it.
    for (size_t i = 0; i < m_notebook->GetPageCount(); ++i) {
        MarkdownView* v = static_cast<MarkdownView*>(m_notebook->GetPage(i));
        if (v && v->filePath() == path) {
            m_notebook->SetSelection(i);
            pushHistory(v, path);
            return;
        }
    }
    bool bom = false;
    std::string err;
    auto content = core::readTextFile(toStd(path), &bom, &err);
    if (!content.has_value()) {
        wxMessageBox("Cannot open file: " + path + "\n" +
                         wxString::FromUTF8(err),
                     "TreeMk", wxOK | wxICON_ERROR);
        return;
    }
    MarkdownView* view = new MarkdownView(m_notebook, themeTokens());
    applyOptions(view);
    view->Bind(TREEMK_EVT_EDIT,
               [this, view](wxCommandEvent&) { markDirty(view); });
    bindLinkEvents(view);
    if (!newTab) {
        delete active();
        view->loadText(*content, bom);
        view->setFilePath(path);
        m_notebook->InsertPage(m_notebook->GetSelection(), view,
                               wxFileName(path).GetFullName(), true);
    } else {
        view->loadText(*content, bom);
        view->setFilePath(path);
        m_notebook->AddPage(view, wxFileName(path).GetFullName(), true);
    }
    m_externalMTime[view->GetId()] = fileMTime(path);
    addRecent(path);
    pushHistory(view, path);
    updateTitle();
}

void MainWindow::onNew(wxCommandEvent&) {
    newTab();
    updateTitle();
}

void MainWindow::onOpen(wxCommandEvent&) {
    wxFileDialog dlg(this, "Open", "", "",
                     "Markdown files (*.md)|*.md|All files (*.*)|*.*",
                     wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() != wxID_CANCEL) {
        if (active() && active()->filePath().empty() &&
            !active()->isModified()) {
            openFile(dlg.GetPath(), false);
        } else {
            openFile(dlg.GetPath());
        }
    }
}

void MainWindow::onSave(wxCommandEvent&) {
    if (MarkdownView* view = active()) {
        saveView(view, false);
    }
}

void MainWindow::onSaveAs(wxCommandEvent&) {
    if (MarkdownView* view = active()) {
        saveView(view, true);
    }
}

void MainWindow::onQuit(wxCommandEvent&) {
    if (m_quitting) {
        return;
    }
    for (size_t i = 0; i < m_notebook->GetPageCount(); ++i) {
        MarkdownView* v = static_cast<MarkdownView*>(m_notebook->GetPage(i));
        if (v && v->isModified() && !confirmDiscard(v)) {
            return;
        }
    }
    m_quitting = true;
    saveSession();
    m_history.Save(*wxConfigBase::Get());
    Destroy();
}

void MainWindow::showFindBar() {
    if (!m_findBar) {
        m_findBar = new wxPanel(this, wxID_ANY, wxDefaultPosition,
                                wxDefaultSize, wxBORDER_SIMPLE);
        auto* row = new wxBoxSizer(wxHORIZONTAL);
        row->Add(new wxStaticText(m_findBar, wxID_ANY, " Find: "), 0,
                 wxALIGN_CENTER_VERTICAL | wxLEFT, 6);
        m_findEdit = new wxTextCtrl(m_findBar, wxID_ANY, "", wxDefaultPosition,
                                    {260, -1}, wxTE_PROCESS_ENTER);
        row->Add(m_findEdit, 0, wxALL, 4);
        auto* prev = new wxButton(m_findBar, wxID_ANY, "<<",
                                  wxDefaultPosition, {32, -1});
        auto* next = new wxButton(m_findBar, wxID_ANY, ">>",
                                  wxDefaultPosition, {32, -1});
        row->Add(prev, 0, wxALL, 2);
        row->Add(next, 0, wxALL, 2);
        row->Add(new wxStaticText(m_findBar, wxID_ANY, "Replace: "), 0,
                 wxALIGN_CENTER_VERTICAL | wxLEFT, 6);
        m_replaceEdit = new wxTextCtrl(m_findBar, wxID_ANY, "",
                                       wxDefaultPosition, {200, -1},
                                       wxTE_PROCESS_ENTER);
        row->Add(m_replaceEdit, 0, wxALL, 4);
        auto* repl = new wxButton(m_findBar, wxID_ANY, "One",
                                  wxDefaultPosition, {40, -1});
        auto* replAll = new wxButton(m_findBar, wxID_ANY, "All",
                                     wxDefaultPosition, {40, -1});
        row->Add(repl, 0, wxALL, 2);
        row->Add(replAll, 0, wxALL, 2);
        m_findLabel = new wxStaticText(m_findBar, wxID_ANY, "");
        row->Add(m_findLabel, 1, wxALIGN_CENTER_VERTICAL | wxLEFT, 8);
        m_findBar->SetSizer(row);
        prev->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { runFind(true); });
        next->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { runFind(false); });
        repl->Bind(wxEVT_BUTTON,
                   [this](wxCommandEvent&) { doReplace(false); });
        replAll->Bind(wxEVT_BUTTON,
                      [this](wxCommandEvent&) { doReplace(true); });
        m_replaceEdit->Bind(wxEVT_TEXT_ENTER,
                            [this](wxCommandEvent&) { doReplace(false); });
        m_replaceEdit->Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent& e) {
            if (e.GetKeyCode() == WXK_ESCAPE) {
                hideFindBar();
            } else {
                e.Skip();
            }
        });
        m_findEdit->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
            MarkdownView* view = active();
            if (!view) {
                return;
            }
            m_lastFind = m_findEdit->GetValue();
            view->setQuery(m_lastFind);
            m_findLabel->SetLabel(m_lastFind.empty()
                                      ? ""
                                      : wxString::Format("%zu matches",
                                                          view->matchCount()));
        });
        m_findEdit->Bind(wxEVT_TEXT_ENTER,
                         [this](wxCommandEvent&) { runFind(false); });
        m_findEdit->Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent& e) {
            if (e.GetKeyCode() == WXK_ESCAPE) {
                hideFindBar();
            } else {
                e.Skip();
            }
        });
    }
    const wxSize sz = GetClientSize();
    m_findBar->SetSize(0, sz.y - 36, sz.x, 36);
    m_findBar->Show();
    m_findBar->Raise();
    m_findEdit->SetFocus();
    m_findEdit->SelectAll();
}

void MainWindow::hideFindBar() {
    if (m_findBar && m_findBar->IsShown()) {
        m_findBar->Hide();
        if (MarkdownView* view = active()) {
            view->clearSearch();
            view->SetFocus();
        }
    }
}

void MainWindow::doReplace(bool all) {
    MarkdownView* view = active();
    if (!view || !m_findEdit) {
        return;
    }
    // Ensure the current find term is the active query before replacing.
    if (m_findEdit->GetValue() != m_lastFind) {
        m_lastFind = m_findEdit->GetValue();
        view->setQuery(m_lastFind);
    }
    const wxString rep = m_replaceEdit ? m_replaceEdit->GetValue()
                                        : wxString();
    const std::size_t remaining =
        all ? view->replaceAll(rep) : view->replaceCurrent(rep);
    if (m_findLabel) {
        m_findLabel->SetLabel(
            wxString::Format("%zu matches", remaining));
    }
}

void MainWindow::runFind(bool backwards) {
    MarkdownView* view = active();
    if (!view || !m_findEdit) {
        return;
    }
    m_lastFind = m_findEdit->GetValue();
    view->setQuery(m_lastFind);
    if (m_findLabel) {
        m_findLabel->SetLabel(
            wxString::Format("%zu matches", view->matchCount()));
    }
    if (!view->gotoMatch(backwards)) {
        SetStatusText("No matches", 2);
    }
}

void MainWindow::onSearchWorkspace(wxCommandEvent&) {
    if (!m_tree || m_tree->root().empty()) {
        SetStatusText("Open a folder first (File > Open Folder)", 3);
        return;
    }
    wxTextEntryDialog ask(this, "Search all markdown files (regex ok):",
                          "Search Workspace");
    if (ask.ShowModal() != wxID_OK || ask.GetValue().empty()) {
        return;
    }
    std::vector<std::pair<std::string, std::string>> docs;
    std::error_code ec;
    int count = 0;
    for (fs::recursive_directory_iterator
             it(m_tree->root().ToUTF8().data(),
                fs::directory_options::skip_permission_denied, ec),
             end;
         !ec && it != end && count < 2000; it.increment(ec)) {
        if (!it->is_regular_file(ec)) {
            continue;
        }
        const std::string p = it->path().string();
        if (!core::isMarkdownFile(p)) {
            continue;
        }
        auto text = core::readTextFile(p);
        if (text.has_value()) {
            docs.emplace_back(p, std::move(*text));
            ++count;
        }
    }
    core::search::SearchOptions o;
    o.regex = true;  // falls back gracefully: invalid regex => no hits
    auto hits = core::search::searchDocuments(docs, ask.GetValue().ToUTF8().data(), o);
    if (hits.empty()) {
        o.regex = false;
        hits = core::search::searchDocuments(docs, ask.GetValue().ToUTF8().data(), o);
    }
    if (hits.empty()) {
        wxMessageBox("No matches", "Search Workspace");
        return;
    }
    wxArrayString rows;
    for (const auto& h : hits) {
        rows.Add(wxString::FromUTF8(wxFileName(h.path).GetFullName()) +
                 ":" + wxString::Format("%zu", h.line + 1) + "  " +
                 wxString::FromUTF8(h.snippet));
        if (rows.size() >= 200) {
            break;
        }
    }
    wxSingleChoiceDialog pick(this, "Matches (first 200):",
                              "Search Workspace", rows);
    if (pick.ShowModal() == wxID_OK) {
        const auto& h = hits[pick.GetSelection()];
        openFile(wxString::FromUTF8(h.path));
        if (MarkdownView* v = active()) {
            v->gotoLine(h.line, h.column);
        }
    }
}

void MainWindow::onFind(wxCommandEvent&) {
    showFindBar();
}

void MainWindow::onFindNext(wxCommandEvent&) {
    showFindBar();
    runFind(false);
}

void MainWindow::onRecent(wxCommandEvent& event) {
    const size_t idx = static_cast<size_t>(event.GetId() - wxID_FILE1);
    if (idx < m_history.GetCount()) {
        openFile(m_history.GetHistoryFile(idx));
    }
}

void MainWindow::addRecent(const wxString& path) {
    m_history.AddFileToHistory(path);  // dedupes + moves to front internally
}

// ---------- session ----------

void MainWindow::saveSession() {
    wxConfigBase* cfg = wxConfigBase::Get();
    cfg->Write("/session/openFiles", wxString());  // clear
    wxString files;
    int activeIdx = static_cast<int>(m_notebook->GetSelection());
    for (size_t i = 0; i < m_notebook->GetPageCount(); ++i) {
        MarkdownView* v = static_cast<MarkdownView*>(m_notebook->GetPage(i));
        if (v && !v->filePath().empty()) {
            if (!files.empty()) {
                files += "|";
            }
            files += v->filePath();
        }
    }
    cfg->Write("/session/openFiles", files);
    cfg->Write("/session/activeTab", activeIdx);
}

void MainWindow::restoreSession() {
    if (!m_ctx.settings().get(core::settings::restoreSession,
                              core::settings::defRestoreSession)) {
        return;
    }
    wxConfigBase* cfg = wxConfigBase::Get();
    wxString files;
    if (cfg->Read("/session/openFiles", &files) && !files.empty()) {
        const wxArrayString paths = wxSplit(files, '|');
        int activeIdx = 0;
        cfg->Read("/session/activeTab", &activeIdx);
        for (size_t i = 0; i < paths.size(); ++i) {
            if (wxFileName::FileExists(paths[i])) {
                openFile(paths[i]);
            }
        }
        if (activeIdx >= 0 && activeIdx < static_cast<int>(
                                       m_notebook->GetPageCount())) {
            m_notebook->SetSelection(activeIdx);
        }
    }
}

// ---------- external change poll ----------

void MainWindow::consumePendingFiles() {
    const wxString dir = treemk::app::configDir();
    const wxString path = dir + "/pending-open.txt";
    if (!wxFileName::FileExists(path)) {
        return;
    }
    // Atomic-ish claim: rename before reading so a secondary appending
    // concurrently recreates the original path instead of racing our read.
    const wxString claim =
        dir + "/pending-open." +
        wxString::Format("%ld.%d", static_cast<long>(::getpid()),
                         ++m_pendingSeq) +
        ".processing";
    if (rename(path.ToUTF8().data(), claim.ToUTF8().data()) != 0) {
        return;  // lost race or vanished; next poll retries
    }
    bool bom = false;
    std::string err;
    auto content = treemk::core::readTextFile(claim.ToUTF8().data(), &bom,
                                              &err);
    if (content.has_value()) {
        size_t pos = 0;
        bool any = false;
        while (pos < content->size()) {
            size_t nl = content->find('\n', pos);
            if (nl == std::string::npos) {
                nl = content->size();
            }
            std::string line = content->substr(pos, nl - pos);
            pos = nl + 1;
            while (!line.empty() && (line.back() == '\r')) {
                line.pop_back();
            }
            if (line.empty()) {
                continue;
            }
            openFile(wxString::FromUTF8(line));
            any = true;
        }
        if (any) {
            Raise();
            RequestUserAttention(wxUSER_ATTENTION_INFO);
            Show(true);
            Iconize(false);
        }
    }
    remove(claim.ToUTF8().data());
}

void MainWindow::checkExternalChanges(wxTimerEvent&) {
    consumePendingFiles();
    for (size_t i = 0; i < m_notebook->GetPageCount(); ++i) {
        MarkdownView* v = static_cast<MarkdownView*>(m_notebook->GetPage(i));
        if (!v || v->filePath().empty()) {
            continue;
        }
        const long long now = fileMTime(v->filePath());
        auto it = m_externalMTime.find(v->GetId());
        if (it == m_externalMTime.end()) {
            m_externalMTime[v->GetId()] = now;
            continue;
        }
        if (now != it->second) {
            it->second = now;
            const int answer = wxMessageBox(
                v->filePath() + " changed on disk. Reload?",
                "TreeMk", wxYES_NO | wxICON_QUESTION);
            if (answer == wxYES) {
                bool bom = false;
                std::string err;
                auto content = core::readTextFile(toStd(v->filePath()), &bom,
                                                  &err);
                if (content.has_value()) {
                    v->loadText(*content, bom);
                    refreshTabTitle(v);
                }
            }
        }
    }
}

}  // namespace treemk::ui
