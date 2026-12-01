#pragma once

#include <wx/dialog.h>
#include <wx/wx.h>

#include "treemk/ai.hpp"
#include "ui/net/HttpClient.hpp"

namespace treemk::app {
class AppContext;
}
namespace treemk::ui {

class MarkdownView;

// AI assistant dialog (plan S6.5, specs/ai.md): ask the configured provider
// to transform/produce markdown; callback flow (no blocking), result shown
// in a read pane, [Insert] puts it at the caret. Single-flight per dialog.
class AiDialog : public wxDialog {
public:
    AiDialog(wxWindow* parent, MarkdownView* view,
             treemk::app::AppContext& ctx);

private:
    void ask();
    MarkdownView* m_view;
    treemk::app::AppContext& m_ctx;
    HttpClient m_http;
    wxTextCtrl* m_instruction = nullptr;
    wxCheckBox* m_withDoc = nullptr;
    wxTextCtrl* m_result = nullptr;
    wxButton* m_send = nullptr;
    wxButton* m_insert = nullptr;
    wxStaticText* m_status = nullptr;
    bool m_busy = false;
};

}  // namespace treemk::ui
