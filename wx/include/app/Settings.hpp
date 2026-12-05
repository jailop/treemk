#pragma once

#include <wx/fileconf.h>
#include <wx/string.h>



#include <memory>

#include "treemk/settings.hpp"

namespace treemk::app {

// ~/.config/TreeMk (honours XDG_CONFIG_HOME) — matches the Qt-era layout and
// is the rendezvous directory for single-instance file forwarding.
wxString configDir();

// wxFileConfig-backed typed settings store. File path matches the Qt-era
// layout (~/.config/TreeMk/TreeMk.conf on Linux) so the S7 importer sees a
// familiar INI; wx writes its own section format on Windows registry by
// default — force file-based on all platforms (plan: settings compatibility).
class Settings {
public:
    Settings();

    bool get(std::string_view key, bool def) const;
    int get(std::string_view key, int def) const;
    wxString get(std::string_view key, std::string_view def) const;

    void set(std::string_view key, bool value);
    void set(std::string_view key, int value);
    void set(std::string_view key, std::string_view value);

    void flush();

private:
    std::unique_ptr<wxFileConfig> m_config;
};

}  // namespace treemk::app
