import QtQuick

QtObject {
    property bool dark: false
    readonly property color canvas: dark ? "#10131a" : "#f6f7fa"
    readonly property color surface: dark ? "#1c202a" : "#ffffff"
    readonly property color surfaceHover: dark ? "#292e3a" : "#f1f3f8"
    readonly property color raised: dark ? "#252a36" : "#f3f5f8"
    readonly property color ink: dark ? "#eef1f7" : "#202535"
    readonly property color secondaryInk: dark ? "#a8afc1" : "#626f84"
    readonly property color subtleInk: dark ? "#7e879a" : "#8991a0"
    readonly property color stroke: dark ? "#353b49" : "#dfe3eb"
    readonly property color accent: dark ? "#8995fa" : "#5868d7"
    readonly property color primary: "#5968d9"
    readonly property color selectionInk: dark ? "#aeb6ff" : "#4150bd"
    readonly property color selectionSurface: dark ? "#303656" : "#e9ebff"
    readonly property color accentHover: dark ? "#9aa4ff" : "#4d5ecb"
    readonly property color accentInk: dark ? "#11141c" : "#ffffff"
    readonly property color success: dark ? "#64c9a3" : "#278c66"
    readonly property color warning: dark ? "#eebd71" : "#ad711b"
    readonly property color danger: dark ? "#f18d94" : "#c44958"
    readonly property int cornerSmall: 8
    readonly property int corner: 11
    readonly property int cornerLarge: 16
    readonly property int motionFast: 140
}
