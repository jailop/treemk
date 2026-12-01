#pragma once

#include <string>

namespace treemk::core {

// Anchor slug of a heading, per docs/specs/links.md §1:
// trim → lowercase → whitespace runs → '-' → strip non-word chars (keep '-'
// and '_') → strip leading/trailing '-'. Input/output are UTF-8.
std::string headingSlug(const std::string& heading);

}  // namespace treemk::core
