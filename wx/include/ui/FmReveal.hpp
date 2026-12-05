#pragma once

#include <wx/string.h>

namespace treemk::ui {

// Reveal a file (or open a directory) in the desktop file manager. wx 3.2
// here was built without wxShowItemInFileBrowser, so this shells out to a
// known file manager's "select" flag, falling back to opening the containing
// directory. Returns false only if nothing could be launched.
bool revealInFileManager(const wxString& path);

}  // namespace treemk::ui
