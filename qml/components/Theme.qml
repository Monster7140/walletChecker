pragma Singleton
import QtQuick 2.9

QtObject {
    readonly property color bg: "#12141C"
    readonly property color surface: "#1A1D29"
    readonly property color surface2: "#222636"
    readonly property color surface3: "#2B3044"
    readonly property color border: "#2F3448"
    readonly property color text: "#E3E8F0"
    readonly property color textDim: "#98A2B8"
    readonly property color textFaint: "#6B748A"
    readonly property color accent: "#7C4DFF"
    readonly property color accent2: "#00B8D4"
    readonly property color success: "#43A047"
    readonly property color danger: "#E53935"
    readonly property color codeBg: "#0E1017"
    readonly property color codeGutter: "#5A6378"
    readonly property color hitLine: "#3A2A14"
    readonly property color diffAdd: "#12351F"
    readonly property color diffDel: "#3D1518"
    readonly property string mono: Qt.platform.os === "windows" ? "Consolas" : "Monospace"
    readonly property int radius: 10

    readonly property var severityNames: ["Critical", "High", "Medium", "Low", "Info"]
    readonly property var severityColors: ["#E53935", "#FB8C00", "#FDD835", "#42A5F5", "#90A4AE"]

    function sevColor(s) { return severityColors[s] !== undefined ? severityColors[s] : "#90A4AE" }
    function sevText(s) { return s === 2 ? "#1A1A1A" : "#FFFFFF" }
}
