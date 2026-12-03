pragma Singleton

import QtQuick

QtObject {
    readonly property color background: "#0B0D14"
    readonly property color surface: "#12151F"
    readonly property color surfaceAlt: "#171B28"
    readonly property color surfaceHover: "#1C2130"
    readonly property color border: "#242A3A"
    readonly property color textPrimary: "#F2F4FA"
    readonly property color textSecondary: "#98A2B8"
    readonly property color textMuted: "#667085"
    readonly property color accent: "#7C5CFF"
    readonly property color accentSoft: "#221D3D"
    readonly property color cyan: "#38BDF8"
    readonly property color success: "#34D399"
    readonly property color warning: "#FBBF24"
    readonly property color danger: "#F87171"

    readonly property int radius: 16
    readonly property int radiusSmall: 10
    readonly property int spacing: 16
    readonly property int pageMargin: 28
    readonly property string fontFamily: "Segoe UI"
}
