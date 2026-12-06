import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

RowLayout {
    id: control
    property string label: ""
    property int value: 100
    property int from: 0
    property int to: 100
    property string suffix: "%"
    property color ink: "#202535"
    property color muted: "#71798a"
    property color accent: "#5968d9"
    property color track: "#dfe3eb"
    property bool editable: true
    signal edited(int value)
    spacing: 9
    Text {
        Layout.preferredWidth: 92
        text: control.label
        color: control.ink
        font.family: "Segoe UI"
        font.pixelSize: 12
        elide: Text.ElideRight
    }
    Slider {
        id: slider
        Layout.fillWidth: true
        from: control.from
        to: control.to
        stepSize: 1
        value: control.value
        enabled: control.editable
        onMoved: control.edited(Math.round(value))
        Accessible.name: control.label
        background: Rectangle {
            x: slider.leftPadding
            y: slider.topPadding + slider.availableHeight / 2 - height / 2
            width: slider.availableWidth
            height: 4
            radius: 2
            color: control.track
            Rectangle {
                width: slider.visualPosition * parent.width
                height: parent.height
                radius: 2
                color: control.accent
            }
        }
        handle: Rectangle {
            x: slider.leftPadding + slider.visualPosition * (slider.availableWidth - width)
            y: slider.topPadding + slider.availableHeight / 2 - height / 2
            width: 15
            height: 15
            radius: 8
            color: slider.pressed ? control.accent : "white"
            border.color: control.accent
            border.width: 2
        }
    }
    Text {
        Layout.preferredWidth: 43
        horizontalAlignment: Text.AlignRight
        text: control.value + control.suffix
        color: control.muted
        font.family: "Segoe UI"
        font.pixelSize: 11
    }
}
