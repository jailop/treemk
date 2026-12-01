# Theme color baselines

Captured from the Qt app at `v0.2-final`: `include/colorpalette.h`
(`ThemeColors` struct) + `src/thememanager/thememanager.cpp`. These become
`ThemeTokens` values in the wx app (plan D3/§3 `ui/theme/`). Values are RGB
decimal; hex given for the two most-used editor colors.

The Qt app derives a QPalette from these + solarized overrides in
`getEditorPalette()`/`getEditorStyleSheet()`. The wx port maps the same tokens
to `wxColour`/`wxGraphicsContext`; the QPalette→CSS machinery is dropped
(native theming, plan §1 of evaluation).

## Editor text/background (the two colors that matter for MarkdownView)

| Scheme | Background (RGB) | Text (RGB) | Notes |
|---|---|---|---|
| Light | 252,250,248 | 70,70,80 | `getLightTheme().background/.text` |
| Dark  | 40,40,45 | 220,215,225 | `getDarkTheme()` first two fields |
| Solarized Light | 253,246,227 | 101,123,131 | hardcoded in `getEditorPalette` |
| Solarized Dark | 0,43,54 | 131,148,150 | hardcoded |
| Sepia (preview only) | see `resources/css/preview-sepia.css` | — | no editor sepia; preview-only theme, dropped into ThemeTokens as a warm scheme |

## Full light palette (struct field order = source order)

```
background          rgb(252,250,248)
backgroundAlt       rgb(247,243,240)
backgroundCode      rgb(245,240,245)
backgroundCodeBlock rgb(242,237,242)
backgroundLatexInline rgb(250,240,250)
backgroundLatexBlock  rgb(245,235,245)
backgroundInclusion   rgb(240,250,240)
backgroundInclusionBroken rgb(255,240,240)
backgroundSelection   rgb(200,220,255)
backgroundCurrentLine rgb(255,255,230)
text                rgb(70,70,80)
textSecondary       rgb(130,130,140)
textSelection       rgb(40,40,50)
textDisabled        rgb(180,180,185)
header              rgb(100,120,200)
link                rgb(120,140,230)
wikiLink            rgb(120,140,230)
brokenLink          rgb(220,100,110)
code                rgb(180,100,140)
listMarker          rgb(100,170,100)
blockquote          rgb(140,140,150)
latex               rgb(170,130,100)
strikethrough       rgb(160,160,165)
inclusion           rgb(70,160,90)
inclusionBroken     rgb(200,80,90)
subtleMarkup        rgb(180,180,190)
syntaxKeyword       rgb(140,110,200)
syntaxString        rgb(110,170,120)
syntaxComment       rgb(150,150,160)
syntaxNumber        rgb(210,150,110)
syntaxFunction      rgb(120,150,210)
syntaxType          rgb(180,140,110)
border              rgb(220,215,225)
borderTable         rgb(215,210,220)
hr                  rgb(210,205,215)
uiWindow            rgb(245,243,248)
uiWindowText        rgb(70,70,80)
uiBase              rgb(252,250,248)
uiAlternateBase     rgb(247,243,240)
uiButton            rgb(242,240,245)
uiButtonText        rgb(70,70,80)
uiButtonTextDisabled rgb(180,180,185)
uiHighlight         rgb(150,170,230)
uiHighlightedText   rgb(255,255,255)
uiToolTipBase       rgb(255,255,235)
uiToolTipText       rgb(70,70,80)
lineNumberBackground rgb(245,243,248)
lineNumberText      rgb(150,150,160)
statusSuccess       rgb(110,180,130)
statusError         rgb(220,120,130)
statusWarning       rgb(230,170,110)
statusInfo          rgb(130,160,220)
predictionText      rgb(150,150,160)
```

## Dark palette (same field order)

```
background          rgb(40,40,45)
backgroundAlt       rgb(50,50,55)
backgroundCode      rgb(55,50,60)
backgroundCodeBlock rgb(50,47,55)
backgroundLatexInline rgb(60,50,65)
backgroundLatexBlock  rgb(58,48,63)
backgroundInclusion   rgb(50,65,55)
backgroundInclusionBroken rgb(70,50,55)
backgroundSelection   rgb(80,100,140)
backgroundCurrentLine rgb(60,60,65)
text                rgb(220,215,225)
textSecondary       rgb(170,165,180)
textSelection       rgb(245,245,250)
textDisabled        rgb(120,120,125)
header              rgb(200,180,255)
link                rgb(180,200,255)
wikiLink            rgb(180,200,255)
brokenLink          rgb(255,160,180)
code                rgb(240,180,210)
listMarker          rgb(180,220,180)
blockquote          rgb(180,180,190)
latex               rgb(250,230,210)
strikethrough       rgb(160,160,170)
inclusion           rgb(160,240,200)
inclusionBroken     rgb(240,150,170)
subtleMarkup        rgb(120,120,130)
syntaxKeyword       rgb(210,180,240)
syntaxString        rgb(180,220,190)
syntaxComment       rgb(130,130,145)
syntaxNumber        rgb(240,200,170)
syntaxFunction      rgb(180,200,240)
syntaxType          rgb(240,210,170)
border              rgb(80,80,90)
borderTable         rgb(85,85,95)
hr                  rgb(90,90,100)
uiWindow            rgb(50,50,55)
uiWindowText        rgb(220,215,225)
uiBase              rgb(40,40,45)
uiAlternateBase     rgb(50,50,55)
uiButton            rgb(55,55,60)
uiButtonText        rgb(220,215,225)
uiButtonTextDisabled rgb(120,120,125)
uiHighlight         rgb(130,150,210)
uiHighlightedText   rgb(255,255,255)
uiToolTipBase       rgb(35,35,40)
uiToolTipText       rgb(220,215,225)
lineNumberBackground rgb(50,50,55)
lineNumberText      rgb(150,150,160)
statusSuccess       rgb(150,220,180)
statusError         rgb(255,180,190)
statusWarning       rgb(250,210,160)
statusInfo          rgb(170,190,240)
predictionText      rgb(120,120,130)
```

## Preview CSS themes

`setTheme` picks `:/css/preview-{light,dark,sepia}.css` (`src/mkeditor/preview.cpp`
~line 265-272). These files are copied into `assets/css/` (own copies) — the
wx app does not use an HTML preview (D1/D2), so these are reference only for
color sampling; re-express as ThemeTokens at S3.
