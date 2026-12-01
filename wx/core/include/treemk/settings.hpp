#pragma once

#include <cstdint>
#include <string_view>

// Settings key names + defaults, aligned with tests/baselines/settings/keys.md
// (the captured reference inventory) so the S7 --import-qt-settings path is a
// copy. Toolkit-free: the wx backend lives in src/app/Settings.hpp.
namespace treemk::core::settings {

inline constexpr std::string_view app = "TreeMk";

// appearance
inline constexpr std::string_view appTheme = "appearance/appTheme";
inline constexpr std::string_view defAppTheme = "system";

// editor (S1 subset wired now; the rest are reserved for their spirals)
inline constexpr std::string_view font = "editor/font";
inline constexpr std::string_view fontSize = "editor/fontSize";
inline constexpr int defFontSize = 11;
inline constexpr std::string_view tabWidth = "editor/tabWidth";
inline constexpr int defTabWidth = 4;
inline constexpr std::string_view wordWrap = "editor/wordWrap";
inline constexpr bool defWordWrap = true;
inline constexpr std::string_view autoIndent = "editor/autoIndent";
inline constexpr bool defAutoIndent = true;
inline constexpr std::string_view autoCloseBrackets =
    "editor/autoCloseBrackets";
inline constexpr bool defAutoCloseBrackets = true;
inline constexpr std::string_view highlightCurrentLine =
    "editor/highlightCurrentLine";
inline constexpr bool defHighlightCurrentLine = true;

// workspace / navigation (S2+)
inline constexpr std::string_view linkSearchDepth = "workspace/linkSearchDepth";
inline constexpr int defLinkSearchDepth = 2;

// general (S1/S2)
inline constexpr std::string_view restoreSession = "general/restoreSession";
inline constexpr bool defRestoreSession = true;
inline constexpr std::string_view confirmDelete = "general/confirmDelete";
inline constexpr bool defConfirmDelete = true;

// session state (window-level, our own namespace; same names as inventory)
inline constexpr std::string_view sessionOpenFiles = "session/openFiles";
inline constexpr std::string_view sessionActiveTab = "session/activeTab";
inline constexpr std::string_view recentFolders = "recentFolders";

}  // namespace treemk::core::settings
