import QtQuick
import QtQuick.Controls.Basic

Switch {
    id: control
    property color accentColor: "#6475ee"
    property color trackColor: "#d9dde7"
    property color textColor: "#202537"

    implicitHeight: 32
    implicitWidth: text ? label.implicitWidth + 62 : 46
    font.family: "Segoe UI"
    font.pixelSize: 13
    opacity: enabled ? 1 : 0.52
    Behavior on opacity { NumberAnimation { duration: 140 } }

    indicator: Rectangle {
        x: 0
        y: (control.height - height) / 2
        width: 44
        height: 24
        radius: 12
        color: control.checked ? control.accentColor :
               control.hovered ? Qt.darker(control.trackColor, 1.08) : control.trackColor
        border.width: control.visualFocus ? 2 : 0
        border.color: control.accentColor
        Behavior on color { ColorAnimation { duration: 140 } }
        Rectangle {
            x: control.checked ? 23 : 3
            y: 3
            width: 18
            height: 18
            radius: 9
            color: "white"
            Behavior on x { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
        }
    }

    contentItem: Text {
        id: label
        text: control.text
        color: control.textColor
        font: control.font
        leftPadding: 55
        verticalAlignment: Text.AlignVCenter
    }
}
