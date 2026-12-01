#include "app/AppContext.hpp"

#include <wx/stdpaths.h>

namespace treemk::app {

AppContext::AppContext() {
    m_configPath =
        wxStandardPaths::Get().GetUserConfigDir() + "/TreeMk/treemk.conf";
}

}  // namespace treemk::app
