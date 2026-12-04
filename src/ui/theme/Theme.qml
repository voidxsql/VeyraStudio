pragma Singleton
import QtQuick
import Veyra 1.0

/// Central design tokens. Components never hardcode colors or spacing.
QtObject {
    id: theme

    readonly property string themeKey: App.settings.theme
    readonly property bool midnight: themeKey === "midnight"
    readonly property bool light: themeKey.indexOf("light") >= 0
    readonly property bool compact: App.settings.uiDensity === "compact"
    readonly property real density: compact ? 0.86 : 1.0

    /// Accent family selected by the theme name. Every family has a light and a
    /// dark variant, and the neutral surfaces follow the same light/dark flag.
    readonly property string family: {
        if (themeKey.indexOf("pink") >= 0) return "pink"
        if (themeKey.indexOf("blue") >= 0) return "blue"
        if (themeKey.indexOf("red") >= 0) return "red"
        if (themeKey.indexOf("green") >= 0) return "green"
        return "violet"
    }

    readonly property color accent: family === "pink" ? (light ? "#DB2777" : "#F472B6")
                                : family === "blue" ? (light ? "#2563EB" : "#60A5FA")
                                : family === "red" ? (light ? "#DC2626" : "#F87171")
                                : family === "green" ? (light ? "#16A34A" : "#4ADE80")
                                : (light ? "#7C5CE0" : "#9B7BFF")
    readonly property color accentHover: family === "pink" ? (light ? "#BE185D" : "#F9A8D4")
                                     : family === "blue" ? (light ? "#1D4ED8" : "#93C5FD")
                                     : family === "red" ? (light ? "#B91C1C" : "#FCA5A5")
                                     : family === "green" ? (light ? "#15803D" : "#86EFAC")
                                     : (light ? "#6D4DD0" : "#B49BFF")
    readonly property color accentPressed: family === "pink" ? (light ? "#9D174D" : "#EC4899")
                                       : family === "blue" ? (light ? "#1E40AF" : "#3B82F6")
                                       : family === "red" ? (light ? "#991B1B" : "#EF4444")
                                       : family === "green" ? (light ? "#166534" : "#22C55E")
                                       : (light ? "#5B3FB8" : "#8560F0")
    readonly property color accentSoft: Qt.alpha(accent, light ? 0.14 : 0.20)
    readonly property color accentFaint: Qt.alpha(accent, light ? 0.08 : 0.12)
    readonly property color accentBorder: Qt.alpha(accent, light ? 0.45 : 0.58)

    // Backgrounds
    readonly property color bg: light ? "#F5F2F8" : midnight ? "#050507" : "#0A0A0D"
    readonly property color bgDeep: light ? "#E9E4F0" : midnight ? "#030304" : "#050507"
    readonly property color surface: light ? "#FFFFFF" : midnight ? "#0F0F13" : "#131316"
    readonly property color surfaceRaised: light ? "#FCFAFF" : midnight ? "#15151A" : "#19191D"
    readonly property color surfaceAlt: light ? "#F1ECF7" : midnight ? "#1C1C22" : "#202027"
    readonly property color surfaceHover: light ? "#E8E1F0" : midnight ? "#25252D" : "#292930"
    readonly property color surfaceActive: light ? "#DED5EA" : midnight ? "#2F2F39" : "#32323B"
    readonly property color overlay: light ? "#66000000" : "#B3000000"

    // Lines
    readonly property color border: light ? "#DED6E8" : midnight ? "#22222A" : "#26262D"
    readonly property color borderStrong: light ? "#C7BCD6" : midnight ? "#373742" : "#3B3B46"
    readonly property color divider: light ? "#E8E1F0" : midnight ? "#1A1A20" : "#1E1E24"

    // Text
    readonly property color textPrimary: light ? "#1D1726" : midnight ? "#F8F6FF" : "#F5F3FA"
    readonly property color textSecondary: light ? "#443C52" : midnight ? "#BCB8CC" : "#B6B2C2"
    readonly property color textMuted: light ? "#6B6179" : midnight ? "#827E94" : "#7E7A8C"
    readonly property color textDisabled: light ? "#9A90A8" : "#5C5868"
    readonly property color textOnAccent: "#FFFFFF"
    readonly property color iconColor: light ? "#3A3348" : "#E9E7F3"

    // Semantic
    readonly property color danger: light ? "#DC2626" : "#F07178"
    readonly property color dangerSoft: Qt.alpha(danger, light ? 0.12 : 0.14)
    readonly property color dangerBorder: Qt.alpha(danger, 0.42)
    readonly property color success: light ? "#16A34A" : "#5DD39E"
    readonly property color successSoft: Qt.alpha(success, light ? 0.12 : 0.14)
    readonly property color warning: light ? "#B45309" : "#E8B85C"
    readonly property color warningSoft: Qt.alpha(warning, light ? 0.12 : 0.14)
    readonly property color info: light ? "#2563EB" : "#7CB8F2"

    // Editing surfaces
    readonly property color canvas: "#040405"
    readonly property color timelineBg: light ? "#F0EBF6" : midnight ? "#0C0C10" : "#0E0E12"
    readonly property color trackBg: light ? "#FFFFFF" : midnight ? "#121217" : "#15151A"
    readonly property color trackAlt: light ? "#F8F4FC" : midnight ? "#16161C" : "#18181E"
    readonly property color rulerBg: light ? "#EEE8F5" : midnight ? "#0F0F14" : "#111116"
    readonly property color playhead: accent
    readonly property color libraryRail: light ? "#F7F3FB" : midnight ? "#101015" : "#141419"
    readonly property color card: light ? "#FAF7FD" : midnight ? "#17171D" : "#1B1B21"

    // Spacing
    readonly property int space1: Math.round(4 * density)
    readonly property int space2: Math.round(8 * density)
    readonly property int space3: Math.round(12 * density)
    readonly property int space4: Math.round(16 * density)
    readonly property int space5: Math.round(20 * density)
    readonly property int space6: Math.round(24 * density)
    readonly property int space8: Math.round(32 * density)
    readonly property int space10: Math.round(40 * density)

    // Radii
    readonly property int radiusXs: 5
    readonly property int radiusSm: 7
    readonly property int radiusMd: 10
    readonly property int radiusLg: 14
    readonly property int radiusXl: 18
    readonly property int radiusPill: 999

    // Typography
    readonly property string fontFamily: "Inter"
    readonly property string monoFamily: "JetBrains Mono"
    readonly property int fontMicro: 10
    readonly property int fontCaption: 11
    readonly property int fontSmall: 12
    readonly property int fontBody: 13
    readonly property int fontSubtitle: 14
    readonly property int fontTitle: 16
    readonly property int fontHeading: 20
    readonly property int fontDisplay: 26

    // Motion
    readonly property int durFast: 110
    readonly property int durNormal: 170
    readonly property int durSlow: 260
    readonly property int easingStandard: Easing.OutCubic

    // Layout
    readonly property int topBarHeight: 58
    readonly property int statusBarHeight: 28
    readonly property int controlHeight: compact ? 30 : 34
    readonly property int controlHeightSmall: compact ? 26 : 30
    readonly property int mediaPanelMin: 260
    readonly property int mediaPanelDefault: 336
    readonly property int libraryRailHeight: compact ? 84 : 96
    readonly property int inspectorMin: 280
    readonly property int inspectorDefault: 320
    readonly property int timelineMin: 180
    readonly property int timelineDefault: 290
    readonly property int trackHeaderWidth: 176
    readonly property int rulerHeight: 32
    readonly property int trackRowHeight: compact ? 46 : 56
    readonly property int panelGap: 8
    readonly property int panelRadius: 14
}
