#pragma once

#include "app/EventBus.hpp"
#include "app/Settings.hpp"
#include "treemk/predict.hpp"

#include <wx/string.h>

namespace treemk::app {

// Owns the application services (no singletons, plan D3). Constructed once by
// the wxApp, passed by reference to windows.
class AppContext {
public:
    AppContext();

    EventBus& bus() { return m_bus; }
    Settings& settings() { return m_settings; }
    treemk::core::predict::WordPredictor& predictor() { return m_predictor; }
    const wxString& configPath() const { return m_configPath; }

private:
    EventBus m_bus;
    Settings m_settings;
    treemk::core::predict::WordPredictor m_predictor;
    wxString m_configPath;
};

}  // namespace treemk::app
