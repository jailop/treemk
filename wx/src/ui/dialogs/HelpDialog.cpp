#include "ui/dialogs/HelpDialog.hpp"

#include <wx/filename.h>
#include <wx/sizer.h>
#include <wx/stdpaths.h>



#include "treemk/fileutils.hpp"
#include "treemk/html.hpp"

namespace treemk::ui {

void HelpDialog::PageWindow::OnLinkClicked(const wxHtmlLinkInfo& link) {
    const wxString href = link.GetHref();
    if (href.StartsWith("http://") || href.StartsWith("https://")) {
        wxLaunchDefaultBrowser(href);
        return;
    }
    if (href.Find(".md") != wxNOT_FOUND) {
        m_owner->openPage(wxFileName(href).GetFullName());
    }
}

wxString HelpDialog::helpDir() {
    // 1) baked-in source tree dir; 2) next to executable; 3) cwd.
    wxFileName baked(TREEMK_HELP_DIR);
    if (baked.DirExists()) {
        return baked.GetFullPath();
    }
    if (wxTheApp && wxTheApp->argc > 0) {
        wxFileName exe(wxTheApp->argv[0]);
        for (int up = 0; up < 4 && exe.GetDirCount() > 0; ++up) {
            exe.RemoveLastDir();
            wxFileName cand = exe;
            cand.AppendDir("docs");
            cand.AppendDir("help");
            if (cand.DirExists()) {
                return cand.GetFullPath();
            }
        }
    }
    wxFileName cwd(wxFileName::GetCwd());
    cwd.AppendDir("docs");
    cwd.AppendDir("help");
    if (cwd.DirExists()) {
        return cwd.GetFullPath();
    }
    return {};
}

HelpDialog::HelpDialog(wxWindow* parent, const wxString& docsDir,
                       const wxString& startPage)
    : wxDialog(parent, wxID_ANY, "TreeMk Help", wxDefaultPosition,
               {680, 560}),
      m_docsDir(docsDir) {
    auto* outer = new wxBoxSizer(wxVERTICAL);
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    m_backBtn = new wxButton(this, wxID_ANY, "< Back");
    m_backBtn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { onBack(); });
    row->Add(m_backBtn, 0, wxALL, 6);
    row->AddStretchSpacer();
    outer->Add(row, 0, wxEXPAND);
    m_html = new PageWindow(this, this);
    outer->Add(m_html, 1, wxEXPAND);
    SetSizer(outer);
    openPage(startPage);
}

bool HelpDialog::openPage(const wxString& file) {
    const wxString path = wxFileName(m_docsDir, file).GetFullPath();
    if (!wxFileName::FileExists(path)) {
        m_html->SetPage("<h2>Help page not found</h2><p>" + file + "</p>");
        return true;
    }
    auto md = treemk::core::readTextFile(path.ToUTF8().data());
    if (!md.has_value()) {
        return false;
    }
    const std::string html = treemk::core::markdownToHtml(*md);
    if (!m_history.empty() && m_histPos + 1 < m_history.size()) {
        m_history.resize(m_histPos + 1);
    }
    if (m_history.empty() || m_history.back() != file) {
        m_history.push_back(file);
        m_histPos = m_history.size() - 1;
    }
    m_backBtn->Enable(m_histPos > 0);
    m_html->SetPage(wxString::FromUTF8(html.data(), html.size()));
    return true;
}

void HelpDialog::onBack() {
    if (m_histPos == 0 || m_history.empty()) {
        return;
    }
    --m_histPos;
    m_backBtn->Enable(m_histPos > 0);
    const wxString file = m_history[m_histPos];
    const wxString path = wxFileName(m_docsDir, file).GetFullPath();
    if (auto md = treemk::core::readTextFile(path.ToUTF8().data())) {
        m_html->SetPage(
            wxString::FromUTF8(treemk::core::markdownToHtml(*md)));
    }
}

}  // namespace treemk::ui
