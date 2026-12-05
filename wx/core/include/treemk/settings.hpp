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

inline constexpr std::string_view lastDateFormat = "editor/lastDateFormat";
inline constexpr std::string_view defLastDateFormat = "yyyy-MM-dd";
inline constexpr std::string_view lastTimeFormat = "editor/lastTimeFormat";
inline constexpr std::string_view defLastTimeFormat = "HH:mm";

// workspace / navigation (S2+)
inline constexpr std::string_view linkSearchDepth = "workspace/linkSearchDepth";
inline constexpr int defLinkSearchDepth = 2;

// general (S1/S2)
inline constexpr std::string_view restoreSession = "general/restoreSession";
inline constexpr bool defRestoreSession = true;
inline constexpr std::string_view confirmDelete = "general/confirmDelete";
inline constexpr bool defConfirmDelete = true;
inline constexpr std::string_view focusMode = "general/focusMode";
inline constexpr bool defFocusMode = false;

// ai (per baselines/settings/keys.md)
inline constexpr std::string_view aiEnabled = "ai/enabled";
inline constexpr bool defAiEnabled = false;
inline constexpr std::string_view aiProvider = "ai/provider";
inline constexpr std::string_view defAiProvider = "ollama";
inline constexpr std::string_view aiOllamaEndpoint = "ai/ollama/endpoint";
inline constexpr std::string_view defAiOllamaEndpoint =
    "http://localhost:11434";
inline constexpr std::string_view aiOllamaModel = "ai/ollama/model";
inline constexpr std::string_view defAiOllamaModel = "llama3.2";
inline constexpr std::string_view aiOllamaTimeout = "ai/ollama/timeout";
inline constexpr int defAiOllamaTimeout = 60;
inline constexpr std::string_view aiOpenaiEndpoint = "ai/openai/endpoint";
inline constexpr std::string_view defAiOpenaiEndpoint =
    "https://api.openai.com/v1";
inline constexpr std::string_view aiOpenaiModel = "ai/openai/model";
inline constexpr std::string_view defAiOpenaiModel = "gpt-4o-mini";
inline constexpr std::string_view aiOpenaiApiKey = "ai/openai/apikey";
// custom assistant persona; empty = builtin default prompt (S8 P8). The
// result-block contract is always appended by core::ai::systemPrompt(custom).
inline constexpr std::string_view aiSystemPrompt = "ai/systemPrompt";
inline constexpr std::string_view defAiSystemPrompt = "";
inline constexpr std::string_view aiOpenaiTimeout = "ai/openai/timeout";
inline constexpr int defAiOpenaiTimeout = 30;

// line break / wrap (S8)
inline constexpr std::string_view lineBreakEnabled =
    "editor/lineBreakEnabled";
inline constexpr bool defLineBreakEnabled = false;
inline constexpr std::string_view lineBreakColumns =
    "editor/lineBreakColumns";
inline constexpr int defLineBreakColumns = 80;

// editor (cont.)
inline constexpr std::string_view enableWordPrediction =
    "editor/enableWordPrediction";
inline constexpr bool defEnableWordPrediction = true;

// session state (window-level, our own namespace; same names as inventory)
inline constexpr std::string_view sessionOpenFiles = "session/openFiles";
inline constexpr std::string_view sessionActiveTab = "session/activeTab";
inline constexpr std::string_view recentFolders = "recentFolders";

}  // namespace treemk::core::settings
