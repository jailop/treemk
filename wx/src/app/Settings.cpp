#include "app/Settings.hpp"

#include <wx/fileconf.h>
#include <wx/stdpaths.h>
#include <wx/utils.h>

namespace treemk::app {
namespace K = treemk::core::settings;

wxString configDir() {
    // XDG location matching the Qt-era layout (~/.config/TreeMk); note
    // wxStandardPaths::GetUserConfigDir() returns $HOME here, so build it
    // explicitly.
    wxString base = wxGetenv("XDG_CONFIG_HOME")
                        ? wxString(wxGetenv("XDG_CONFIG_HOME"))
                        : wxGetHomeDir() + "/.config";
    return base + "/TreeMk";
}

Settings::Settings() {
    const wxString dir = configDir();
    m_config = std::make_unique<wxFileConfig>(
        "TreeMk", "TreeMk", dir + "/treemk.conf", dir + "/treemk.conf",
        0);
    m_config->SetPath("/");
}

bool Settings::get(std::string_view key, bool def) const {
    bool v = def;
    m_config->Read(wxString::FromUTF8(key.data(), key.size()), &v, def);
    return v;
}

int Settings::get(std::string_view key, int def) const {
    long v = def;
    m_config->Read(wxString::FromUTF8(key.data(), key.size()), &v, def);
    return static_cast<int>(v);
}

wxString Settings::get(std::string_view key, std::string_view def) const {
    wxString v;
    if (!m_config->Read(wxString::FromUTF8(key.data(), key.size()), &v)) {
        return wxString::FromUTF8(def.data(), def.size());
    }
    return v;
}

void Settings::set(std::string_view key, bool value) {
    m_config->Write(wxString::FromUTF8(key.data(), key.size()), value);
}

void Settings::set(std::string_view key, int value) {
    m_config->Write(wxString::FromUTF8(key.data(), key.size()),
                    static_cast<long>(value));
}

void Settings::set(std::string_view key, std::string_view value) {
    m_config->Write(wxString::FromUTF8(key.data(), key.size()),
                    wxString::FromUTF8(value.data(), value.size()));
}

void Settings::flush() {
    m_config->Flush();
}

}  // namespace treemk::app
