pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

Rectangle {
    id: preview
    property var appearance: ({})
    property color cursorColor: "#5968d9"
    property string cursorName: "Mouse"
    property bool showName: true
    property bool dark: false
    property color ink: dark ? "#eef1f7" : "#202535"
    property color muted: dark ? "#a8afc1" : "#6d7482"
    property color tile: dark ? "#252a36" : "#f6f7fa"
    property color line: dark ? "#394050" : "#e3e6ed"
    implicitHeight: 144
    radius: 12
    color: tile
    border.color: line

    function option(key, fallback) {
        return appearance && appearance[key] !== undefined ? appearance[key] : fallback
    }

    RowLayout {
        anchors.fill: parent
        anchors.margins: 14
        spacing: 8
        Repeater {
            model: ["Seta", "Mão", "Texto", "Redim."]
            delegate: ColumnLayout {
                id: variation
                required property int index
                required property string modelData
                Layout.fillWidth: true
                spacing: 7
                Canvas {
                    id: glyphCanvas
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: 92
                    Layout.preferredHeight: 88
                    property var settings: preview.appearance
                    property color hue: preview.cursorColor
                    onSettingsChanged: requestPaint()
                    onHueChanged: requestPaint()
                    onAvailableChanged: if (available) requestPaint()
                    onPaint: {
                        const ctx = getContext("2d")
                        ctx.reset()
                        const style = Number(preview.option("style", 0))
                        const size = Number(preview.option("scale", 100)) / 100 * (style === 1 ? .65 : .76)
                        const opacity = Number(preview.option("opacity", 100)) / 100
                        const outline = Number(preview.option("outlineWidth", 1))
                        ctx.save()
                        ctx.globalAlpha = opacity
                        ctx.translate(width / 2, height / 2)
                        ctx.scale(size, size)
                        ctx.translate(-30, -33)
                        ctx.fillStyle = preview.cursorColor.toString()
                        ctx.strokeStyle = String(preview.option("outlineColor", "#10141e"))
                        ctx.lineWidth = Math.max(.5, outline)
                        ctx.lineJoin = "round"
                        function strokeShape(weight) {
                            if (outline > 0) {
                                ctx.strokeStyle = String(preview.option("outlineColor", "#10141e"))
                                ctx.lineWidth = weight + outline * 2
                                ctx.stroke()
                            }
                            ctx.strokeStyle = preview.cursorColor.toString()
                            ctx.lineWidth = weight
                            ctx.stroke()
                        }
                        if (preview.option("shadow", false)) {
                            ctx.shadowColor = "rgba(0,0,0,0.26)"
                            ctx.shadowBlur = 4
                            ctx.shadowOffsetY = 2
                        }
                        if (variation.index === 0 && style === 2) {
                            ctx.beginPath()
                            ctx.arc(30, 33, 12, 0, 2 * Math.PI)
                            ctx.moveTo(30, 14); ctx.lineTo(30, 52)
                            ctx.moveTo(11, 33); ctx.lineTo(49, 33)
                            strokeShape(2)
                        } else if (variation.index === 0) {
                            ctx.beginPath()
                            ctx.moveTo(18, 11); ctx.lineTo(18, 49); ctx.lineTo(27, 40)
                            ctx.lineTo(34, 55); ctx.lineTo(40, 52); ctx.lineTo(33, 37)
                            ctx.lineTo(46, 37); ctx.closePath()
                            ctx.fill(); if (outline > 0) ctx.stroke()
                        } else if (variation.index === 1) {
                            ctx.beginPath()
                            ctx.moveTo(19, 35); ctx.quadraticCurveTo(13, 30, 11, 35)
                            ctx.lineTo(23, 53); ctx.quadraticCurveTo(26, 57, 32, 57)
                            ctx.lineTo(43, 57); ctx.quadraticCurveTo(48, 57, 49, 50)
                            ctx.lineTo(49, 32); ctx.quadraticCurveTo(49, 26, 44, 27)
                            ctx.quadraticCurveTo(41, 23, 38, 26)
                            ctx.quadraticCurveTo(35, 22, 32, 26)
                            ctx.lineTo(32, 17); ctx.quadraticCurveTo(32, 11, 27, 11)
                            ctx.quadraticCurveTo(22, 11, 22, 17)
                            ctx.lineTo(22, 38); ctx.closePath()
                            ctx.fill(); if (outline > 0) ctx.stroke()
                        } else if (variation.index === 2) {
                            ctx.lineCap = "round"
                            ctx.beginPath(); ctx.moveTo(24, 13); ctx.lineTo(36, 13)
                            ctx.moveTo(30, 13); ctx.lineTo(30, 52)
                            ctx.moveTo(24, 52); ctx.lineTo(36, 52)
                            strokeShape(3)
                        } else {
                            ctx.lineCap = "round"
                            ctx.beginPath(); ctx.moveTo(15, 48); ctx.lineTo(45, 18)
                            ctx.moveTo(15, 36); ctx.lineTo(15, 48); ctx.lineTo(27, 48)
                            ctx.moveTo(33, 18); ctx.lineTo(45, 18); ctx.lineTo(45, 30)
                            strokeShape(3)
                        }
                        if (preview.option("clickHighlight", false)) {
                            ctx.shadowBlur = 0
                            ctx.beginPath(); ctx.arc(30, 34, 20, 0, 2 * Math.PI)
                            ctx.strokeStyle = preview.cursorColor.toString()
                            ctx.globalAlpha = .32
                            ctx.lineWidth = 2
                            ctx.stroke()
                        }
                        ctx.restore()
                    }
                }
                Text {
                    Layout.alignment: Qt.AlignHCenter
                    text: variation.modelData
                    color: preview.muted
                    font.family: "Segoe UI"
                    font.pixelSize: 11
                }
            }
        }
    }
    Text {
        visible: preview.showName
        x: preview.option("namePosition", 0) === 2 ? 8 :
           preview.option("namePosition", 0) === 3 || preview.option("namePosition", 0) === 4 ?
           (preview.width - width) / 2 : preview.width - width - 8
        y: preview.option("namePosition", 0) === 3 ? 6 : preview.height - height - 5
        text: preview.cursorName
        width: Math.min(implicitWidth, preview.width / 2)
        color: preview.cursorColor
        opacity: Number(preview.option("nameOpacity", 100)) / 100
        font.family: "Segoe UI"
        font.pixelSize: Math.max(10, Number(preview.option("nameSize", 12)))
        elide: Text.ElideRight
    }
}
