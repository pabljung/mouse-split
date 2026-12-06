import QtQuick
import QtQuick.Controls.Basic

TextField {
    id: field
    property color surfaceColor: "#ffffff"
    property color mutedColor: "#6d7482"
    property color textColor: "#202537"
    property color borderColor: "#e1e5ed"
    property color accentColor: "#6475ee"

    implicitHeight: 38
    font.family: "Segoe UI"
    font.pixelSize: 13
    opacity: enabled ? 1 : 0.52
    Behavior on opacity { NumberAnimation { duration: 140 } }
    color: textColor
    placeholderTextColor: mutedColor
    leftPadding: 12
    rightPadding: 12
    selectByMouse: true
    background: Rectangle {
        radius: 9
        color: field.surfaceColor
        border.width: field.activeFocus ? 2 : 1
        border.color: field.activeFocus ? field.accentColor : field.borderColor
        Behavior on border.color { ColorAnimation { duration: 140 } }
    }
}
