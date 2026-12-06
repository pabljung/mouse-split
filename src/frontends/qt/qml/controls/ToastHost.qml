pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import MouseSplit

Item {
    id: host
    property bool dark: false
    property int maxVisible: 4
    property int nextId: 1
    implicitWidth: 320
    implicitHeight: messages.implicitHeight

    function push(kind, title, message) {
        const normalized = ["success", "warning", "error", "info"].indexOf(kind) >= 0 ? kind : "info"
        if (notices.count > 0) {
            const last = notices.get(notices.count - 1)
            if (last.kind === normalized && last.title === title && last.message === message)
                return
        }
        notices.append({ "uid": nextId++, "kind": normalized, "leaving": false,
                         "title": String(title || ""), "message": String(message || "") })
        while (notices.count > maxVisible)
            notices.remove(0)
    }

    function dismiss(uid, remove) {
        for (let i = 0; i < notices.count; ++i) {
            if (notices.get(i).uid === uid) {
                if (remove)
                    notices.remove(i)
                else
                    notices.setProperty(i, "leaving", true)
                return
            }
        }
    }

    Design { id: designTokens; dark: host.dark }
    ListModel { id: notices }

    Column {
        id: messages
        width: parent.width
        spacing: 8

        Repeater {
            model: notices
            delegate: Rectangle {
                id: toast
                required property int uid
                required property string kind
                required property string title
                required property string message
                required property bool leaving
                property bool entered: false
                width: messages.width
                implicitHeight: Math.max(58, content.implicitHeight + 24)
                radius: designTokens.corner
                color: designTokens.raised
                border.color: designTokens.stroke
                opacity: entered && !leaving ? 1 : 0
                transform: Translate { x: toast.entered && !toast.leaving ? 0 : 12
                    Behavior on x { NumberAnimation { duration: designTokens.motionFast; easing.type: Easing.OutCubic } }
                }
                Behavior on opacity { NumberAnimation { duration: designTokens.motionFast } }
                Component.onCompleted: entered = true
                Accessible.role: Accessible.AlertMessage
                Accessible.name: title + (message.length ? ". " + message : "")

                Row {
                    id: content
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: 14
                    anchors.rightMargin: 8
                    spacing: 10

                    AppIcon {
                        anchors.verticalCenter: parent.verticalCenter
                        glyph: toast.kind === "success" ? "check" : toast.kind
                        ink: toast.kind === "error" ? designTokens.danger :
                             toast.kind === "warning" ? designTokens.warning :
                             toast.kind === "success" ? designTokens.success : designTokens.accent
                        width: 19
                        height: 19
                    }

                    Column {
                        width: Math.max(0, content.width - 19 - closeButton.width - 20)
                        spacing: 2
                        Text {
                            text: toast.title
                            width: parent.width
                            color: designTokens.ink
                            font.family: "Segoe UI"
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }
                        Text {
                            text: toast.message
                            width: parent.width
                            visible: text.length > 0
                            color: designTokens.secondaryInk
                            font.family: "Segoe UI"
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                            maximumLineCount: 3
                            elide: Text.ElideRight
                        }
                    }

                    Button {
                        id: closeButton
                        width: 26
                        height: 26
                        Accessible.name: "Fechar notificação"
                        onClicked: host.dismiss(toast.uid, false)
                        enabled: !toast.leaving
                        background: Rectangle {
                            radius: 6
                            color: closeButton.hovered ? designTokens.surfaceHover : "transparent"
                            border.width: closeButton.visualFocus ? 2 : 0
                            border.color: designTokens.accent
                        }
                        contentItem: Item {
                            AppIcon {
                                anchors.centerIn: parent
                                width: 15
                                height: 15
                                glyph: "close"
                                ink: designTokens.secondaryInk
                            }
                        }
                    }
                }

                Timer {
                    interval: toast.kind === "error" ? 11000 : 5200
                    running: !toast.leaving
                    onTriggered: host.dismiss(toast.uid, false)
                }
                Timer {
                    interval: designTokens.motionFast + 10
                    running: toast.leaving
                    onTriggered: host.dismiss(toast.uid, true)
                }
            }
        }
    }
}
