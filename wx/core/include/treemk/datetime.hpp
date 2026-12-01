#pragma once

#include <string>
#include <string_view>

// Date/time format translation (plan S7.5). The UI keeps Qt-style format
// tokens for settings compatibility ("yyyy-MM-dd", "HH:mm"); core converts
// them to strftime patterns consumed by wxDateTime::Format. Unknown literal
// text passes through. Toolkit-free + unit-testable.
namespace treemk::core::dt {

// Translate a Qt-style format to strftime. Supported tokens: yyyy yy MM dd
// HH hh mm ss (single-quoted sections are literal, '' escapes a quote).
std::string toStrftime(std::string_view qtFormat);

}  // namespace treemk::core::dt
