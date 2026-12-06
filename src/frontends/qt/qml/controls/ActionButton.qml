import QtQuick
import QtQuick.Controls.Basic

Button {
    id: button

    property bool prominent: false
    property bool quiet: false
    property string iconGlyph: ""
    property color accentColor: "#6475ee"
    property color surfaceColor: "#ffffff"
    property color hoverColor: "#f2f4f8"
    property color textColor: "#202537"
    property color borderColor: "#e1e5ed"

    implicitHeight: 38
    implicitWidth: Math.max(86, label.implicitWidth + (iconGlyph.length ? 27 : 0) + 32)
    font.family: "Segoe UI"
    font.pixelSize: 13
    font.weight: prominent ? Font.DemiBold : Font.Medium
    Accessible.name: text
    opacity: enabled ? 1 : 0.52
    Behavior on opacity { NumberAnimation { duration: 140 } }

    background: Rectangle {
        radius: 10
        color: button.prominent ? (button.down ? Qt.darker(button.accentColor, 1.08)
                                            : button.hovered ? Qt.lighter(button.accentColor, 1.08) : button.accentColor)
                                : button.down ? Qt.darker(button.hoverColor, 1.04)
                                              : button.hovered ? button.hoverColor : button.surfaceColor
        border.width: button.visualFocus ? 2 : button.quiet || button.prominent ? 0 : 1
        border.color: button.visualFocus ? button.accentColor : button.borderColor
        Behavior on color { ColorAnimation { duration: 140 } }
        Behavior on border.color { ColorAnimation { duration: 140 } }
    }

    contentItem: Item {
        scale: button.down ? 0.97 : 1
        Behavior on scale { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
        Row {
            anchors.centerIn: parent
            spacing: 8
            AppIcon {
                visible: button.iconGlyph.length > 0
                width: visible ? 18 : 0
                height: 18
                glyph: button.iconGlyph
                ink: button.prominent ? "white" : button.textColor
            }
            Text {
                id: label
                text: button.text
                color: button.prominent ? "white" : button.textColor
                font: button.font
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
        }
    }
}
