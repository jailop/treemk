#pragma once

#include <wx/choice.h>
#include <wx/dialog.h>
#include <wx/spinctrl.h>
#include <wx/wx.h>

namespace treemk::app {
class AppContext;
}

namespace treemk::ui {

// Settings dialog v1 (plan S3.8): theme, editor font size/family, wrap,
// autoIndent, autoClose, prediction, restore session, confirm delete,
// link search depth. Writes core Settings; returns whether live-appliable
// values changed (caller re-themes tabs).
class SettingsDialog : public wxDialog {
public:
    SettingsDialog(wxWindow* parent, treemk::app::AppContext& ctx);

    bool themeOrFontChanged() const { return m_appearanceDirty; }

private:
    void onOk(wxCommandEvent& event);

    treemk::app::AppContext& m_ctx;
    wxChoice* m_theme = nullptr;
    wxSpinCtrl* m_fontSize = nullptr;
    wxTextCtrl* m_fontFace = nullptr;
    wxCheckBox* m_autoIndent = nullptr;
    wxCheckBox* m_autoClose = nullptr;
    wxCheckBox* m_restoreSession = nullptr;
    wxCheckBox* m_confirmDelete = nullptr;
    wxSpinCtrl* m_linkDepth = nullptr;
    bool m_appearanceDirty = false;
};

}  // namespace treemk::ui
