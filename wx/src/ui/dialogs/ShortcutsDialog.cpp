#include "ui/dialogs/ShortcutsDialog.hpp"

#include <wx/dataview.h>
#include <wx/sizer.h>

namespace treemk::ui {
namespace {
struct Row {
    const wchar_t* keys;
    const wchar_t* what;
};
constexpr Row kRows[] = {
    {L"General", L""},
    {L"Ctrl-N", L"New tab"},
    {L"Ctrl-O", L"Open file"},
    {L"Ctrl-Shift-O", L"Open folder"},
    {L"Ctrl-S / Ctrl-Shift-S", L"Save / Save as"},
    {L"Ctrl-P", L"Quick open (fuzzy)"},
    {L"Ctrl-W", L"Close tab"},
    {L"Ctrl-Q", L"Quit"},
    {L"F1", L"Help"},
    {L"Editing", L""},
    {L"Ctrl-Z / Ctrl-Y", L"Undo / Redo (typing coalesces)"},
    {L"Ctrl-C / X / V", L"Copy / Cut / Paste (bitmap paste saves image)"},
    {L"Ctrl-Backspace / Delete", L"Delete word left / right"},
    {L"Enter", L"New line; continues lists & tasks; exits empty item"},
    {L"Tab / Shift-Tab", L"Accept prediction / indent list item"},
    {L"()[]{} backtick", L"Auto-close pairs, skip-over, wrap selection"},
    {L"Ctrl+Space", L"Toggle task checkbox"},
    {L"Ctrl-D / Ctrl-T", L"Insert date / time"},
    {L"Ctrl-M", L"Insert formula or diagram"},
    {L"Navigation", L""},
    {L"Arrows / Home / End", L"Move; Home smart to first non-space"},
    {L"Ctrl-Left / Right", L"Word left / right"},
    {L"Ctrl-Up / Down", L"Move list item (on lists) / paragraph"},
    {L"Alt-Left / Alt-Right", L"Back / Forward history"},
    {L"PgUp / PgDn", L"Scroll half page"},
    {L"Shift + any move", L"Extend selection"},
    {L"Ctrl+click / Ctrl+Enter", L"Follow link under cursor"},
    {L"Ctrl+Shift+M", L"Toggle syntax-fade source mode"},
    {L"Find & search", L""},
    {L"Ctrl-F", L"Find bar (regex); Enter next, Shift-F prev, Esc close"},
    {L"Ctrl-G / Ctrl-Shift-F", L"Find next / previous"},
    {L"Ctrl-Shift-H", L"Search workspace"},
    {L"Ctrl-Shift-A", L"AI assistant"},
    {L"Editing extras", L""},
    {L"Ctrl-Shift-B", L"Break long lines at wrap column"},
    {L"Ctrl-Shift-J", L"Join lines / paragraph"},
    {L"Window", L""},
    {L"F9", L"Toggle side panel"},
    {L"F11", L"Toggle focus mode"},
};
}  // namespace

ShortcutsDialog::ShortcutsDialog(wxWindow* parent)
    : wxDialog(parent, wxID_ANY, "Keyboard Shortcuts", wxDefaultPosition,
               {520, 560}) {
    auto* outer = new wxBoxSizer(wxVERTICAL);
    auto* list = new wxDataViewListCtrl(this, wxID_ANY);
    list->AppendTextColumn("Key(s)", wxDATAVIEW_CELL_INERT, 220);
    list->AppendTextColumn("Action", wxDATAVIEW_CELL_INERT, 260);
    for (const Row& r : kRows) {
        wxVector<wxVariant> v;
        v.push_back(wxVariant(r.keys));
        v.push_back(wxVariant(r.what));
        list->AppendItem(v);
    }
    outer->Add(list, 1, wxEXPAND | wxALL, 8);
    outer->Add(CreateSeparatedButtonSizer(wxOK), 0,
               wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);
    SetSizer(outer);
}

}  // namespace treemk::ui
