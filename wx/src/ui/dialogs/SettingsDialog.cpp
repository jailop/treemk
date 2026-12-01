#include "ui/dialogs/SettingsDialog.hpp"

#include <wx/choice.h>
#include <wx/checkbox.h>
#include <wx/spinctrl.h>
#include <wx/statline.h>

#include "app/AppContext.hpp"
#include "app/Settings.hpp"
#include "treemk/settings.hpp"

namespace treemk::ui {
namespace K = treemk::core::settings;

SettingsDialog::SettingsDialog(wxWindow* parent, treemk::app::AppContext& ctx)
    : wxDialog(parent, wxID_ANY, "Settings", wxDefaultPosition, wxDefaultSize,
               wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
      m_ctx(ctx) {
    auto& st = ctx.settings();

    auto* outer = new wxBoxSizer(wxVERTICAL);
    auto* grid = new wxFlexGridSizer(2, 12, 8);
    grid->AddGrowableCol(1, 1);

    auto addRow = [&](const wxString& label, wxWindow* field) {
        grid->Add(new wxStaticText(this, wxID_ANY, label), 0,
                  wxALIGN_CENTER_VERTICAL);
        grid->Add(field, 1, wxEXPAND);
    };

    addRow("Appearance:",
           m_theme = new wxChoice(this, wxID_ANY));
    m_theme->Append("System");
    m_theme->Append("Light");
    m_theme->Append("Dark");
    m_theme->Append("Sepia");
    const wxString mode =
        st.get(K::appTheme, K::defAppTheme);
    m_theme->SetStringSelection(
        mode == "light"    ? "Light"
        : mode == "dark"   ? "Dark"
        : mode == "sepia"  ? "Sepia"
                           : "System");

    m_fontSize = new wxSpinCtrl(this, wxID_ANY, "", wxDefaultPosition,
                                {90, -1}, wxSP_ARROW_KEYS, 7, 32,
                                st.get(K::fontSize, K::defFontSize));
    addRow("Editor font size:", m_fontSize);

    m_fontFace = new wxTextCtrl(
        this, wxID_ANY,
        st.get(K::font, std::string_view{}), wxDefaultPosition, {220, -1});
    m_fontFace->SetHint("(platform default)");
    addRow("Editor font:", m_fontFace);

    grid->Add(new wxStaticLine(this), 0, wxEXPAND | wxTOP | wxBOTTOM, 4);
    grid->AddSpacer(0);

    m_autoIndent = new wxCheckBox(this, wxID_ANY, "Auto-indent & list continue");
    m_autoIndent->SetValue(st.get(K::autoIndent, K::defAutoIndent));
    addRow("", m_autoIndent);

    m_autoClose = new wxCheckBox(this, wxID_ANY, "Auto-close brackets");
    m_autoClose->SetValue(st.get(K::autoCloseBrackets,
                                 K::defAutoCloseBrackets));
    addRow("", m_autoClose);

    m_restoreSession =
        new wxCheckBox(this, wxID_ANY, "Restore session on startup");
    m_restoreSession->SetValue(st.get(K::restoreSession,
                                      K::defRestoreSession));
    addRow("", m_restoreSession);

    m_confirmDelete =
        new wxCheckBox(this, wxID_ANY, "Confirm before deleting files");
    m_confirmDelete->SetValue(st.get(K::confirmDelete, K::defConfirmDelete));
    addRow("", m_confirmDelete);

    m_linkDepth = new wxSpinCtrl(this, wxID_ANY, "", wxDefaultPosition,
                                 {90, -1}, wxSP_ARROW_KEYS, 0, 8,
                                 st.get(K::linkSearchDepth,
                                        K::defLinkSearchDepth));
    addRow("Link search depth:", m_linkDepth);

    outer->Add(grid, 1, wxEXPAND | wxALL, 16);
    outer->Add(CreateSeparatedButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND |
                                                                wxLEFT |
                                                                wxRIGHT |
                                                                wxBOTTOM,
               12);
    SetSizerAndFit(outer);
    SetMinSize({420, -1});

    Bind(wxEVT_BUTTON, &SettingsDialog::onOk, this, wxID_OK);
}

void SettingsDialog::onOk(wxCommandEvent& event) {
    auto& st = m_ctx.settings();
    const wxString prevTheme = st.get(K::appTheme, K::defAppTheme);
    const int prevSize = st.get(K::fontSize, K::defFontSize);
    const wxString prevFace = st.get(K::font, std::string_view{});

    const wxString newTheme =
        m_theme->GetStringSelection().Lower();
    st.set(K::appTheme, newTheme.ToUTF8().data());
    st.set(K::fontSize, m_fontSize->GetValue());
    st.set(K::font, m_fontFace->GetValue().ToUTF8().data());
    st.set(K::autoIndent, m_autoIndent->GetValue());
    st.set(K::autoCloseBrackets, m_autoClose->GetValue());
    st.set(K::restoreSession, m_restoreSession->GetValue());
    st.set(K::confirmDelete, m_confirmDelete->GetValue());
    st.set(K::linkSearchDepth, m_linkDepth->GetValue());
    st.flush();

    m_appearanceDirty = newTheme != prevTheme ||
                        m_fontSize->GetValue() != prevSize ||
                        m_fontFace->GetValue() != prevFace;
    event.Skip();
}

}  // namespace treemk::ui
