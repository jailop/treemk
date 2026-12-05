#include "ui/dialogs/AiSettingsDialog.hpp"

#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/spinctrl.h>
#include <wx/statline.h>

#include "app/AppContext.hpp"
#include "app/Settings.hpp"
#include "treemk/ai.hpp"
#include "treemk/settings.hpp"

namespace treemk::ui {
namespace K = treemk::core::settings;

AiSettingsDialog::AiSettingsDialog(wxWindow* parent,
                                   treemk::app::AppContext& ctx)
    : wxDialog(parent, wxID_ANY, "AI Providers & Prompts", wxDefaultPosition,
               wxDefaultSize,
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

    m_enabled = new wxCheckBox(this, wxID_ANY, "Enable AI assistant");
    m_enabled->SetValue(st.get(K::aiEnabled, K::defAiEnabled));
    addRow("", m_enabled);

    m_provider = new wxChoice(this, wxID_ANY);
    m_provider->Append("Ollama");
    m_provider->Append("OpenAI-compatible");
    m_provider->SetStringSelection(
        st.get(K::aiProvider, K::defAiProvider) == "openai"
            ? "OpenAI-compatible"
            : "Ollama");
    addRow("Active provider:", m_provider);

    grid->Add(new wxStaticLine(this), 0, wxEXPAND | wxTOP | wxBOTTOM, 4);
    grid->AddSpacer(0);

    addRow("Ollama endpoint:",
           m_ollamaEndpoint = new wxTextCtrl(
               this, wxID_ANY,
               st.get(K::aiOllamaEndpoint, K::defAiOllamaEndpoint)));
    addRow("Ollama model:",
           m_ollamaModel = new wxTextCtrl(
               this, wxID_ANY, st.get(K::aiOllamaModel, K::defAiOllamaModel)));
    addRow("Ollama timeout (s):",
           m_ollamaTimeout = new wxSpinCtrl(
               this, wxID_ANY, "", wxDefaultPosition, {90, -1},
               wxSP_ARROW_KEYS, 1, 600,
               st.get(K::aiOllamaTimeout, K::defAiOllamaTimeout)));

    grid->Add(new wxStaticLine(this), 0, wxEXPAND | wxTOP | wxBOTTOM, 4);
    grid->AddSpacer(0);

    addRow("OpenAI endpoint:",
           m_openaiEndpoint = new wxTextCtrl(
               this, wxID_ANY,
               st.get(K::aiOpenaiEndpoint, std::string_view{})));
    m_openaiEndpoint->SetHint(std::string(K::defAiOpenaiEndpoint.data(),
                                          K::defAiOpenaiEndpoint.size()) +
                              " (or PARVO_BASE_URL)");
    addRow("OpenAI model:",
           m_openaiModel = new wxTextCtrl(
               this, wxID_ANY, st.get(K::aiOpenaiModel, std::string_view{})));
    m_openaiModel->SetHint(std::string(K::defAiOpenaiModel.data(),
                                       K::defAiOpenaiModel.size()) +
                           " (or PARVO_MODEL)");
    addRow("API key:",
           m_openaiKey = new wxTextCtrl(
               this, wxID_ANY, st.get(K::aiOpenaiApiKey, std::string_view{}),
               wxDefaultPosition, wxDefaultSize, wxTE_PASSWORD));
    m_openaiKey->SetHint("or PARVO_API_KEY env");
    addRow("OpenAI timeout (s):",
           m_openaiTimeout = new wxSpinCtrl(
               this, wxID_ANY, "", wxDefaultPosition, {90, -1},
               wxSP_ARROW_KEYS, 1, 600,
               st.get(K::aiOpenaiTimeout, K::defAiOpenaiTimeout)));

    grid->Add(new wxStaticLine(this), 0, wxEXPAND | wxTOP | wxBOTTOM, 4);
    grid->AddSpacer(0);

    addRow("System prompt:",
           m_prompt = new wxTextCtrl(
               this, wxID_ANY, st.get(K::aiSystemPrompt, std::string_view{}),
               wxDefaultPosition, {420, 110},
               wxTE_MULTILINE | wxTE_DONTWRAP));
    m_prompt->SetHint("(empty = built-in writing-assistant prompt; the "
                      "```result output contract is appended automatically "
                      "when missing)");

    auto* reset = new wxButton(this, wxID_ANY, "Reset to default");
    reset->Bind(wxEVT_BUTTON, &AiSettingsDialog::onResetPrompt, this);
    addRow("", reset);

    outer->Add(grid, 1, wxEXPAND | wxALL, 16);
    outer->Add(CreateSeparatedButtonSizer(wxOK | wxCANCEL), 0,
               wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 12);
    SetSizerAndFit(outer);
    SetMinSize({480, -1});

    Bind(wxEVT_BUTTON, &AiSettingsDialog::onOk, this, wxID_OK);
}

void AiSettingsDialog::onResetPrompt(wxCommandEvent&) {
    m_prompt->Clear();
}

void AiSettingsDialog::onOk(wxCommandEvent& event) {
    auto& st = m_ctx.settings();
    st.set(K::aiEnabled, m_enabled->GetValue());
    st.set(K::aiProvider,
           m_provider->GetStringSelection() == "OpenAI-compatible"
               ? "openai"
               : "ollama");
    st.set(K::aiOllamaEndpoint, m_ollamaEndpoint->GetValue().ToUTF8().data());
    st.set(K::aiOllamaModel, m_ollamaModel->GetValue().ToUTF8().data());
    st.set(K::aiOllamaTimeout, m_ollamaTimeout->GetValue());
    st.set(K::aiOpenaiEndpoint, m_openaiEndpoint->GetValue().ToUTF8().data());
    st.set(K::aiOpenaiModel, m_openaiModel->GetValue().ToUTF8().data());
    st.set(K::aiOpenaiApiKey, m_openaiKey->GetValue().ToUTF8().data());
    st.set(K::aiOpenaiTimeout, m_openaiTimeout->GetValue());
    st.set(K::aiSystemPrompt, m_prompt->GetValue().ToUTF8().data());
    st.flush();
    event.Skip();
}

}  // namespace treemk::ui
