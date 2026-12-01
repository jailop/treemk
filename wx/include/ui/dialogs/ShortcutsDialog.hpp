#pragma once

#include <wx/dialog.h>
#include <wx/wx.h>

namespace treemk::ui {

// Static shortcuts reference (plan S7.6). Full data-driven editing from the
// ActionRegistry lands in S8; this dialog mirrors specs/keys.md + the menus.
class ShortcutsDialog : public wxDialog {
public:
    explicit ShortcutsDialog(wxWindow* parent);
};

}  // namespace treemk::ui
