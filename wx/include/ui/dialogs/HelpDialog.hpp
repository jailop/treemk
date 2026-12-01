#pragma once

#include <wx/dialog.h>
#include <wx/html/htmlwin.h>
#include <wx/wx.h>

#include <vector>

namespace treemk::ui {

// Help viewer (plan S7.4): wxHtmlWindow rendering the app's own markdown
// docs (core::markdownToHtml), with in-dialog navigation for relative .md
// links and Back. No browser engine (D2).
class HelpDialog : public wxDialog {
public:
    HelpDialog(wxWindow* parent, const wxString& docsDir,
               const wxString& startPage = "index.md");

    static wxString helpDir();  // discovery next to exe / baked-in / cwd

private:
    bool openPage(const wxString& file);
    void onBack();

    class PageWindow;
    PageWindow* m_html = nullptr;
    wxString m_docsDir;
    std::vector<wxString> m_history;
    size_t m_histPos = 0;
    wxButton* m_backBtn = nullptr;
};

// Inner html window needing link-event access to the dialog.
class HelpDialog::PageWindow : public wxHtmlWindow {
public:
    PageWindow(wxWindow* parent, HelpDialog* owner)
        : wxHtmlWindow(parent, wxID_ANY), m_owner(owner) {}

protected:
    void OnLinkClicked(const wxHtmlLinkInfo& link) override;

private:
    HelpDialog* m_owner;
};

}  // namespace treemk::ui
