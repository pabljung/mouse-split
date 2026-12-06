pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic

ComboBox {
    id: combo
    property color surfaceColor: "#ffffff"
    property color hoverColor: "#f2f4f8"
    property color textColor: "#202537"
    property color mutedColor: "#6d7482"
    property color borderColor: "#e1e5ed"
    property color accentColor: "#6475ee"

    implicitHeight: 38
    font.family: "Segoe UI"
    font.pixelSize: 13
    opacity: enabled ? 1 : 0.52
    Behavior on opacity { NumberAnimation { duration: 140 } }
    leftPadding: 12
    rightPadding: 32

    background: Rectangle {
        radius: 10
        color: combo.hovered || combo.popup.visible ? combo.hoverColor : combo.surfaceColor
        border.color: combo.activeFocus ? combo.accentColor : combo.borderColor
        border.width: combo.activeFocus ? 2 : 1
        Behavior on color { ColorAnimation { duration: 140 } }
        Behavior on border.color { ColorAnimation { duration: 140 } }
    }

    contentItem: Text {
        text: combo.displayText
        leftPadding: combo.leftPadding
        rightPadding: combo.rightPadding
        color: combo.textColor
        font: combo.font
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    indicator: AppIcon {
        x: combo.width - width - 12
        y: (combo.height - height) / 2
        width: 15
        height: 15
        glyph: "chevron-down"
        ink: combo.mutedColor
    }

    delegate: ItemDelegate {
        id: option
        required property int index
        width: combo.width - 8
        height: 34
        text: combo.textAt(option.index)
        highlighted: combo.highlightedIndex === option.index
        font: combo.font
        contentItem: Text {
            text: option.text
            color: combo.textColor
            font: combo.font
            verticalAlignment: Text.AlignVCenter
            leftPadding: 9
            elide: Text.ElideRight
        }
        background: Rectangle {
            radius: 7
            color: option.highlighted || option.hovered ? combo.hoverColor : combo.surfaceColor
            Behavior on color { ColorAnimation { duration: 120 } }
        }
    }

    popup: Popup {
        y: combo.height + 4
        width: combo.width
        implicitHeight: Math.min(230, contentItem.implicitHeight + 8)
        padding: 4
        background: Rectangle {
            radius: 10
            color: combo.surfaceColor
            border.color: combo.borderColor
        }
        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: combo.popup.visible ? combo.delegateModel : null
            currentIndex: combo.highlightedIndex
            ScrollIndicator.vertical: ScrollIndicator {}
        }
    }
}
