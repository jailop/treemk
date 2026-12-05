#include "ui/dialogs/AiDialog.hpp"

#include <wx/checkbox.h>
#include <wx/sizer.h>
#include <wx/utils.h>
#include <wx/statline.h>

#include "app/AppContext.hpp"
#include "app/Settings.hpp"
#include "treemk/settings.hpp"
#include "ui/editor/MarkdownView.hpp"

namespace treemk::ui {
namespace K = treemk::core::settings;

AiDialog::AiDialog(wxWindow* parent, MarkdownView* view,
                   treemk::app::AppContext& ctx)
    : wxDialog(parent, wxID_ANY, "AI Assistant", wxDefaultPosition,
               {560, 480}),
      m_view(view),
      m_ctx(ctx),
      m_http(this) {
    auto* outer = new wxBoxSizer(wxVERTICAL);

    outer->Add(new wxStaticText(this, wxID_ANY,
                                "  Instruction for the assistant:"),
               0, wxTOP | wxLEFT, 8);
    m_instruction = new wxTextCtrl(
        this, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
        wxTE_MULTILINE);
    m_instruction->SetMinSize({-1, 60});
    outer->Add(m_instruction, 0, wxEXPAND | wxALL, 8);

    m_withDoc = new wxCheckBox(this, wxID_ANY,
                               "Include document content as context");
    m_withDoc->SetValue(true);
    outer->Add(m_withDoc, 0, wxLEFT | wxBOTTOM, 10);

    m_send = new wxButton(this, wxID_ANY, "&Send");
    m_insert = new wxButton(this, wxID_ANY, "&Insert Result",
                            wxDefaultPosition, wxDefaultSize,
                            wxBORDER_SIMPLE);
    m_insert->Enable(false);
    auto* btnRow = new wxBoxSizer(wxHORIZONTAL);
    btnRow->Add(m_send, 0, wxRIGHT, 8);
    btnRow->Add(m_insert, 0);
    btnRow->AddStretchSpacer();
    m_status = new wxStaticText(this, wxID_ANY, "");
    btnRow->Add(m_status, 0, wxALIGN_CENTER_VERTICAL);
    outer->Add(btnRow, 0, wxEXPAND | wxLEFT | wxRIGHT, 8);

    outer->Add(new wxStaticLine(this), 0, wxEXPAND | wxALL, 8);
    m_result = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition,
                              wxDefaultSize,
                              wxTE_MULTILINE | wxTE_READONLY);
    outer->Add(m_result, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);

    SetSizer(outer);
    m_send->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { ask(); });
    m_insert->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        m_view->insertText(m_result->GetValue().ToUTF8().data());
        EndModal(wxID_OK);
    });

    Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent& e) {
        if (m_busy) {
            m_status->SetLabel("Waiting for reply... (Esc when done)");
            e.Veto();
            return;
        }
        e.Skip();
    });

    if (!HttpClient::available()) {
        m_status->SetLabel("curl not found — AI disabled");
        m_send->Enable(false);
    }
}

void AiDialog::ask() {
    if (m_busy) {
        return;
    }
    const std::string instruction = m_instruction->GetValue().ToUTF8().data();
    if (instruction.empty()) {
        m_status->SetLabel("Enter an instruction first.");
        return;
    }
    const std::string content =
        m_withDoc->GetValue() ? m_view->text() : std::string();

    // Env fallbacks (PARVO_*) so a fresh Void binary works without editing
    // the settings file; explicit settings win.
    auto env = [](const char* n) -> wxString {
        return wxGetenv(n) ? wxString(wxGetenv(n)) : wxString();
    };
    const bool envHasOpenai = !env("PARVO_API_KEY").empty() &&
                              !env("PARVO_BASE_URL").empty();
    const wxString providerCfg = m_ctx.settings().get(
        std::string(K::aiProvider),
        envHasOpenai ? std::string_view("openai") : std::string_view("ollama"));
    const bool openai = providerCfg == "openai";
    core::ai::ProviderConfig cfg;
    std::string user = core::ai::userPrompt(instruction, content);
    core::ai::Request req =
        openai
            ? [&] {
                  wxString ep = m_ctx.settings().get(
                      std::string(K::aiOpenaiEndpoint),
                      std::string_view{});
                  if (ep.empty()) {
                      ep = env("PARVO_BASE_URL");
                  }
                  if (ep.empty()) {
                      ep = wxString::FromUTF8(K::defAiOpenaiEndpoint.data(),
                                              K::defAiOpenaiEndpoint.size());
                  }
                  cfg.endpoint = ep.ToUTF8().data();
                  wxString mdl = m_ctx.settings().get(
                      std::string(K::aiOpenaiModel), std::string_view{});
                  if (mdl.empty()) {
                      mdl = env("PARVO_MODEL");
                  }
                  if (mdl.empty()) {
                      mdl = wxString::FromUTF8(K::defAiOpenaiModel.data(),
                                               K::defAiOpenaiModel.size());
                  }
                  cfg.model = mdl.ToUTF8().data();
                  wxString ak = m_ctx.settings().get(
                      std::string(K::aiOpenaiApiKey), std::string_view{});
                  if (ak.empty()) {
                      ak = env("PARVO_API_KEY");
                  }
                  cfg.apiKey = ak.ToUTF8().data();
                  cfg.timeoutSec = m_ctx.settings().get(
                      std::string(K::aiOpenaiTimeout),
                      K::defAiOpenaiTimeout);
                  return core::ai::openaiRequest(
                      cfg,
                      core::ai::systemPrompt(m_ctx.settings().get(
                          std::string(K::aiSystemPrompt),
                          std::string_view{}).ToUTF8().data()),
                      user);
              }()
            : [&] {
                  cfg.endpoint = m_ctx.settings().get(
                      std::string(K::aiOllamaEndpoint),
                      K::defAiOllamaEndpoint).ToUTF8().data();
                  cfg.model = m_ctx.settings().get(
                                  std::string(K::aiOllamaModel),
                                  K::defAiOllamaModel)
                                  .ToUTF8()
                                  .data();
                  cfg.timeoutSec = m_ctx.settings().get(
                      std::string(K::aiOllamaTimeout),
                      K::defAiOllamaTimeout);
                  return core::ai::ollamaRequest(
                      cfg,
                      core::ai::systemPrompt(m_ctx.settings().get(
                                std::string(K::aiSystemPrompt),
                                std::string_view{}).ToUTF8().data()) +
                          "\n\n" + user);
              }();

    m_busy = true;
    m_send->Enable(false);
    m_status->SetLabel("Waiting for " + wxString(cfg.model) + "...");

    bool openaiKind = openai;
    int timeoutSec = cfg.timeoutSec > 0 ? cfg.timeoutSec : 60;
    auto onDone = [this, openaiKind](HttpResponse resp) {
        m_busy = false;
        m_send->Enable(true);
        std::string raw;
        std::string err;
        if (!resp.ok() && resp.error.empty() && !resp.body.empty()) {
            err = "HTTP " + std::to_string(resp.status);
        } else if (!resp.error.empty()) {
            err = resp.error;
        } else {
            raw = openaiKind ? core::ai::parseOpenaiResponse(resp.body, &err)
                             : core::ai::parseOllamaResponse(resp.body, &err);
            if (err.empty() && raw.empty()) {
                err = "empty response";
            }
        }
        if (!err.empty()) {
            m_status->SetLabel("Error");
            m_result->SetValue(wxString::FromUTF8(err));
            m_insert->Enable(false);
            return;
        }
        const std::string result = core::ai::extractResult(raw);
        m_status->SetLabel("");
        m_result->SetValue(wxString::FromUTF8(result));
        m_insert->Enable(!result.empty());
    };

    if (openai) {
        m_http.postJson(req.url, req.jsonBody, req.bearerToken, timeoutSec,
                        onDone);
    } else {
        m_http.postJson(req.url, req.jsonBody, "", timeoutSec, onDone);
    }
}

}  // namespace treemk::ui
