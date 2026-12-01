#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"

#include <wx/colour.h>
#include <wx/version.h>

// Proves wx links and runs headless (D4).
TEST_CASE("smoke: wx types usable without a display") {
    wxColour c(252, 250, 248);
    CHECK(c.Red() == 252);
    CHECK(wxMAJOR_VERSION >= 3);
}
