import QtQuick
import QtQuick.Controls.Basic

Button {
    id: button

    property bool prominent: false
    property bool quiet: false
    property color accentColor: "#6475ee"
    property color surfaceColor: "#ffffff"
    property color hoverColor: "#f2f4f8"
    property color textColor: "#202537"
    property color borderColor: "#e1e5ed"

    implicitHeight: 38
    implicitWidth: Math.max(86, label.implicitWidth + 32)
    font.family: "Segoe UI"
    font.pixelSize: 13
    Accessible.name: text

    background: Rectangle {
        radius: 10
        color: !button.enabled ? button.hoverColor :
               button.down ? Qt.darker(button.prominent ? button.accentColor : button.hoverColor, 1.05) :
               button.prominent ? button.accentColor :
               button.hovered ? button.hoverColor : button.surfaceColor
        border.width: button.visualFocus ? 2 : button.quiet || button.prominent ? 0 : 1
        border.color: button.visualFocus ? (button.prominent ? "white" : button.accentColor) : button.borderColor
        Behavior on color { ColorAnimation { duration: 130 } }
    }

    contentItem: Text {
        id: label
        text: button.text
        color: button.prominent ? "white" : button.enabled ? button.textColor : "#969ba8"
        font: button.font
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
}
