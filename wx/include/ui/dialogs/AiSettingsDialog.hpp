#pragma once

#include <wx/choice.h>
#include <wx/dialog.h>
#include <wx/spinctrl.h>
#include <wx/wx.h>

namespace treemk::app {
class AppContext;
}

namespace treemk::ui {

// AI providers & prompts editor (plan S8 P8): edits the core settings keys
// ai/enabled, ai/provider, ai/ollama/{endpoint,model,timeout},
// ai/openai/{endpoint,model,apikey,timeout} and the custom system prompt
// ai/systemPrompt (empty = builtin default; the ```result contract is always
// appended by core::ai::systemPrompt(custom) unless already present).
class AiSettingsDialog : public wxDialog {
public:
    AiSettingsDialog(wxWindow* parent, treemk::app::AppContext& ctx);

private:
    void onOk(wxCommandEvent& event);
    void onResetPrompt(wxCommandEvent& event);

    treemk::app::AppContext& m_ctx;
    wxCheckBox* m_enabled = nullptr;
    wxChoice* m_provider = nullptr;
    wxTextCtrl* m_ollamaEndpoint = nullptr;
    wxTextCtrl* m_ollamaModel = nullptr;
    wxSpinCtrl* m_ollamaTimeout = nullptr;
    wxTextCtrl* m_openaiEndpoint = nullptr;
    wxTextCtrl* m_openaiModel = nullptr;
    wxTextCtrl* m_openaiKey = nullptr;
    wxSpinCtrl* m_openaiTimeout = nullptr;
    wxTextCtrl* m_prompt = nullptr;
};

}  // namespace treemk::ui
