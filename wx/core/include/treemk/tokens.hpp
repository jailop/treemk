#pragma once

namespace treemk::core {

// Raw palette values transcribed from tests/baselines/theme/colors.md
// (light/dark full tables + solarized editor pairs). RGB triples.
struct Rgb {
    unsigned char r, g, b;
};

namespace palette {
// Light
inline constexpr Rgb kLightBackground{252, 250, 248};
inline constexpr Rgb kLightText{70, 70, 80};
inline constexpr Rgb kLightSecondary{130, 130, 140};
inline constexpr Rgb kLightSelection{200, 220, 255};
inline constexpr Rgb kLightSelectionText{40, 40, 50};
inline constexpr Rgb kLightCurrentLine{255, 255, 230};
inline constexpr Rgb kLightHeading{100, 120, 200};
inline constexpr Rgb kLightLink{120, 140, 230};
inline constexpr Rgb kLightCode{180, 100, 140};
inline constexpr Rgb kLightCodeBackground{245, 240, 245};
inline constexpr Rgb kLightBlockquote{140, 140, 150};
inline constexpr Rgb kLightListMarker{100, 170, 100};
inline constexpr Rgb kLightSubtleMarkup{180, 180, 190};
inline constexpr Rgb kLightBorder{220, 215, 225};
inline constexpr Rgb kLightBrokenLink{220, 100, 110};
inline constexpr Rgb kLightBackgroundAlt{247, 243, 240};
// Dark
inline constexpr Rgb kDarkBackground{40, 40, 45};
inline constexpr Rgb kDarkText{220, 215, 225};
inline constexpr Rgb kDarkSecondary{170, 165, 180};
inline constexpr Rgb kDarkSelection{80, 100, 140};
inline constexpr Rgb kDarkSelectionText{245, 245, 250};
inline constexpr Rgb kDarkCurrentLine{60, 60, 65};
inline constexpr Rgb kDarkHeading{200, 180, 255};
inline constexpr Rgb kDarkLink{180, 200, 255};
inline constexpr Rgb kDarkCode{240, 180, 210};
inline constexpr Rgb kDarkCodeBackground{55, 50, 60};
inline constexpr Rgb kDarkBlockquote{180, 180, 190};
inline constexpr Rgb kDarkListMarker{180, 220, 180};
inline constexpr Rgb kDarkSubtleMarkup{120, 120, 130};
inline constexpr Rgb kDarkBorder{80, 80, 90};
inline constexpr Rgb kDarkBrokenLink{255, 160, 180};
inline constexpr Rgb kDarkBackgroundAlt{50, 50, 55};
// Solarized editor pairs (baselines theme/colors.md table)
inline constexpr Rgb kSolarizedLightBackground{253, 246, 227};
inline constexpr Rgb kSolarizedLightText{101, 123, 131};
inline constexpr Rgb kSolarizedDarkBackground{0, 43, 54};
inline constexpr Rgb kSolarizedDarkText{131, 148, 150};
inline constexpr Rgb kSepiaBrokenLink{176, 60, 70};
inline constexpr Rgb kSepiaBackgroundAlt{239, 230, 213};
// Sepia (warm scheme; derived: ivory base from the preview stylesheet family)
inline constexpr Rgb kSepiaBackground{248, 240, 227};
inline constexpr Rgb kSepiaText{90, 75, 60};
}  // namespace palette

enum class ThemeKind { Light, Dark, Sepia };

}  // namespace treemk::core
