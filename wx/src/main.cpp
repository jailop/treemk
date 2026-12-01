#include <memory>
#include <wx/cmdline.h>
#include <wx/image.h>
#include <wx/stdpaths.h>
#include <wx/filename.h>
#include <wx/snglinst.h>
#include <wx/wx.h>

#include "app/AppContext.hpp"
#include "ui/window/MainWindow.hpp"

namespace {

class TreeMkApp : public wxApp {
public:
    bool OnInit() override {
        if (!wxApp::OnInit()) {
            return false;
        }
        SetAppName("TreeMk");
        wxInitAllImageHandlers();
        m_ipcLock.reset(new wxSingleInstanceChecker(
            "treemk-instance-lock"));
        if (m_ipcLock->IsAnotherRunning()) {
            wxLogWarning("Another TreeMk instance is already running.");
        }
        m_ctx.reset(new treemk::app::AppContext());

        treemk::ui::MainWindow* frame =
            new treemk::ui::MainWindow(*m_ctx);
        for (const wxString& path : m_filesToOpen) {
            frame->openFile(path);
        }
        frame->Show(true);
        return true;
    }

    void OnInitCmdLine(wxCmdLineParser& parser) override {
        wxApp::OnInitCmdLine(parser);
        parser.AddParam("file.md", wxCMD_LINE_VAL_STRING,
                        wxCMD_LINE_PARAM_MULTIPLE | wxCMD_LINE_PARAM_OPTIONAL);
    }

    bool OnCmdLineParsed(wxCmdLineParser& parser) override {
        for (size_t i = 0; i < parser.GetParamCount(); ++i) {
            m_filesToOpen.Add(parser.GetParam(i));
        }
        return wxApp::OnCmdLineParsed(parser);
    }

private:
    std::unique_ptr<treemk::app::AppContext> m_ctx;
    std::unique_ptr<wxSingleInstanceChecker> m_ipcLock;
    wxArrayString m_filesToOpen;
};

}  // namespace

wxIMPLEMENT_APP(TreeMkApp);
