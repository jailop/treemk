#include "ui/FmReveal.hpp"

#include <wx/arrstr.h>
#include <wx/filename.h>
#include <wx/utils.h>

#include <string>
#include <vector>

namespace treemk::ui {
namespace {

struct Fm {
    const char* exe;
    bool supportsSelect;
};

// Ordered best-first. Void has no fixed desktop, so probe what is installed.
// supportsSelect = the FM highlights the file via "--select <path>".
// pcmanfm 1.x (GTK, Void's usual) has no --select: it opens the folder
// instead, so supportsSelect=false there. pcmanfm-qt supports it.
const Fm kFms[] = {
    {"pcmanfm-qt", true},
    {"dolphin", true},
    {"nautilus", true},
    {"nemo", true},
    {"thunar", true},   // thunar accepts a file arg and selects it
    {"pcmanfm", false},
};

// Locate an executable on $PATH (wxFindExecutableName is unavailable in this
// wx build). Returns the full path, or empty if not found.
wxString findInPath(const char* name) {
    wxString p = wxString::FromUTF8(getenv("PATH") ? getenv("PATH") : "");
    for (const wxString& dir : wxSplit(p, ':')) {
        if (dir.empty()) {
            continue;
        }
        wxFileName cand(wxFileName(dir, wxString::FromUTF8(name)));
        if (cand.FileExists() && cand.IsFileExecutable()) {
            return cand.GetFullPath();
        }
    }
    return wxString();
}

bool launch(const std::vector<wxString>& args) {
    // wxExecute(const char* const*, ...) avoids shell quoting: args are passed
    // as argv directly, so paths with spaces are safe.
    std::vector<std::string> storage;
    storage.reserve(args.size());
    for (const wxString& a : args) {
        storage.push_back(a.ToUTF8().data());
    }
    std::vector<const char*> argv;
    argv.reserve(storage.size());
    for (const std::string& a : storage) {
        argv.push_back(a.c_str());
    }
    return wxExecute(argv.data(), wxEXEC_ASYNC) != 0;
}

}  // namespace

bool revealInFileManager(const wxString& path) {
    if (path.empty()) {
        return false;
    }
    const wxFileName fn(path);
    const bool isDir = fn.DirExists();
    const wxString dir = isDir ? path : fn.GetPath();
    const bool hasFile = !isDir;

    for (const Fm& fm : kFms) {
        const wxString exe = findInPath(fm.exe);
        if (exe.empty()) {
            continue;
        }
        std::vector<wxString> argv;
        argv.push_back(exe);
        if (hasFile && fm.supportsSelect) {
            argv.push_back(wxString("--select"));
            argv.push_back(path);
        } else if (!dir.empty()) {
            argv.push_back(dir);
        } else {
            continue;
        }
        if (launch(argv)) {
            return true;
        }
    }

    // Last resort: hand the containing directory to the default handler.
    if (!dir.empty()) {
        return wxLaunchDefaultApplication(dir);
    }
    return false;
}

}  // namespace treemk::ui
