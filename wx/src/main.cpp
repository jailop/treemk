#include <cstdlib>
#include <memory>
#include <wx/cmdline.h>
#include <wx/log.h>

#include "treemk/fileutils.hpp"
#include <wx/image.h>
#include <wx/stdpaths.h>
#include <wx/filename.h>
#include <wx/snglinst.h>
#include <wx/file.h>
#include <wx/wx.h>

#include <wx/filename.h>

#include "app/AppContext.hpp"
#include "app/Settings.hpp"
#include "treemk/importqt.hpp"
#include "ui/window/MainWindow.hpp"

namespace {

// Rendezvous file the secondary instance appends to; MainWindow renames it
// away atomically before processing (concurrent appenders then recreate it).
wxString pendingFilesPath() {
    return treemk::app::configDir() + "/pending-open.txt";
}

bool writePendingFiles(const wxArrayString& files) {
    const wxString path = pendingFilesPath();
    if (!wxFileName::DirExists(wxPathOnly(path)) &&
        !wxFileName(wxPathOnly(path)).Mkdir(0700, wxPATH_MKDIR_FULL)) {
        return false;
    }
    wxFile f;
    if (!f.Open(path, wxFile::write_append)) {
        return false;
    }
    for (const wxString& file : files) {
        // NUL/newline-free paths only (pragmatic; markdown files).
        if (file.find('\n') != wxString::npos) {
            continue;
        }
        f.Write(file + "\n");
    }
    f.Close();
    return true;
}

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
            // Forward files to the primary via a rendezvous file in the
            // config dir (polled by MainWindow every 2s — simpler and more
            // robust than wx IPC sockets, which need private API to
            // subclass on wx 3.2). No files -> old warning-only behaviour.
            if (!m_filesToOpen.empty() && writePendingFiles(m_filesToOpen)) {
                return false;  // primary will open them; exit quietly
            }
            wxLogWarning("Another TreeMk instance is already running "
                         "(files not forwarded).");
        }
        m_ctx.reset(new treemk::app::AppContext());
        if (m_importQt) {
            importQtSettings();
            return false;  // headless utility: exit without opening a window
        }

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
        parser.AddSwitch("", "import-qt-settings",
                         "Import settings from the Qt app config and exit");
        parser.AddParam("file.md", wxCMD_LINE_VAL_STRING,
                        wxCMD_LINE_PARAM_MULTIPLE | wxCMD_LINE_PARAM_OPTIONAL);
    }

    bool OnCmdLineParsed(wxCmdLineParser& parser) override {
        m_importQt = parser.Found("import-qt-settings");
        for (size_t i = 0; i < parser.GetParamCount(); ++i) {
            m_filesToOpen.Add(parser.GetParam(i));
        }
        return wxApp::OnCmdLineParsed(parser);
    }

private:
    void importQtSettings() {
        wxString base = wxGetenv("XDG_CONFIG_HOME")
                            ? wxString(wxGetenv("XDG_CONFIG_HOME"))
                            : wxGetHomeDir() + "/.config";
        const wxFileName src(base + "/TreeMk", "TreeMk.conf");
        if (!src.FileExists()) {
            wxLogWarning("Qt settings file not found: %s",
                         src.GetFullPath());
            return;
        }
        std::string err;
        auto text = treemk::core::readTextFile(src.GetFullPath().ToUTF8().data(),
                                               nullptr, &err);
        if (!text.has_value()) {
            wxLogWarning("Cannot read %s", src.GetFullPath());
            return;
        }
        int copied = 0;
        auto& st = m_ctx->settings();
        for (const auto& kv : treemk::core::importqt::parse(*text)) {
            if (treemk::core::importqt::skipKey(kv.key)) {
                continue;
            }
            // Type-preserving copy: bool/int keys per the baselines table.
            if (kv.value == "true" || kv.value == "false") {
                st.set(kv.key, kv.value == "true");
            } else if (!kv.value.empty() &&
                       kv.value.find_first_not_of("-0123456789") ==
                           std::string::npos) {
                st.set(kv.key, std::atoi(kv.value.c_str()));
            } else {
                st.set(kv.key, kv.value);
            }
            ++copied;
        }
        st.flush();
        wxLogStatus("Imported %d settings from %s", copied,
                    src.GetFullPath());
    }

    std::unique_ptr<treemk::app::AppContext> m_ctx;
    bool m_importQt = false;
    std::unique_ptr<wxSingleInstanceChecker> m_ipcLock;
    wxArrayString m_filesToOpen;
};

}  // namespace

wxIMPLEMENT_APP(TreeMkApp);
