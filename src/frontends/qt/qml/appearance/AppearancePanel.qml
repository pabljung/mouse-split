pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import MouseSplit

Rectangle {
    id: panel
    property bool dark: false
    property color surface: dark ? "#1c202a" : "#ffffff"
    property color raised: dark ? "#252a36" : "#f3f5f8"
    property color ink: dark ? "#eef1f7" : "#202535"
    property color muted: dark ? "#a8afc1" : "#6d7482"
    property color line: dark ? "#353b4a" : "#e3e6ed"
    property color accent: "#5968d9"
    property color cursorColor: accent
    property string cursorName: "Mouse"
    property bool showName: true
    property bool editable: true
    property var values: defaults()
    property string savedJson: JSON.stringify(defaults())
    property bool dirty: JSON.stringify(values) !== savedJson
    signal restoreRequested()
    signal showNameEdited(bool checked)
    signal colorPicked(string color)
    signal pickCustomColor()
    implicitHeight: body.implicitHeight + 40
    radius: 16
    color: surface
    border.color: line

    function defaults() {
        return { scale: 100, opacity: 100, outlineWidth: 0,
                 outlineColor: "#10141e", style: 0,
                 nameSize: 14, nameOpacity: 100, namePosition: 0,
                 shadow: false, clickHighlight: false }
    }
    function load(device) {
        const stored = device && device.appearance ? device.appearance : {}
        const next = Object.assign(defaults(), stored)
        values = next
        savedJson = JSON.stringify(next)
    }
    function edit(key, value) {
        const next = Object.assign({}, values)
        next[key] = value
        values = next
    }
    function usePreset(index) {
        const next = Object.assign({}, defaults())
        if (index === 1) {
            next.scale = 85; next.outlineWidth = 1
            next.nameSize = 11; next.shadow = false
        } else if (index === 2) {
            next.scale = 135; next.outlineWidth = 3
            next.nameSize = 15; next.clickHighlight = true
        } else if (index === 3) {
            next.style = 2; next.scale = 115
            next.outlineWidth = 2; next.namePosition = 4
        }
        values = next
    }

    ColumnLayout {
        id: body
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 20
        spacing: 12
        RowLayout {
            Layout.fillWidth: true
            AppIcon { glyph: "paint"; ink: panel.accent; Layout.preferredWidth: 19; Layout.preferredHeight: 19 }
            Text {
                text: "Aparência do cursor"
                color: panel.ink
                font.family: "Segoe UI"
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }
            Item { Layout.fillWidth: true }
            Text {
                Layout.maximumWidth: 190
                text: panel.cursorName
                color: panel.muted
                elide: Text.ElideRight
                font.family: "Segoe UI"
                font.pixelSize: 11
            }
        }
        Text {
            Layout.fillWidth: true
            text: "Veja o resultado antes de salvar. A forma muda conforme o contexto do Windows."
            color: panel.muted
            wrapMode: Text.WordWrap
            font.family: "Segoe UI"
            font.pixelSize: 11
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 9
            Text {
                text: "Cor"
                color: panel.ink
                font.pixelSize: 12
                Layout.preferredWidth: 44
            }
            Repeater {
                model: ["#5968d9", "#1aa9a1", "#e58852", "#db6387", "#c39934", "#69758b"]
                delegate: Rectangle {
                    id: swatch
                    required property string modelData
                    color: modelData
                    Layout.preferredWidth: 25
                    Layout.preferredHeight: 25
                    radius: 13
                    border.width: activeFocus || panel.cursorColor.toString().toLowerCase() === modelData ? 3 : 1
                    border.color: activeFocus ? panel.accent :
                                  panel.cursorColor.toString().toLowerCase() === modelData ? panel.ink : panel.line
                    opacity: panel.editable ? 1 : .45
                    activeFocusOnTab: panel.editable
                    Accessible.role: Accessible.Button
                    Accessible.name: "Cor " + modelData
                    Keys.onReturnPressed: panel.colorPicked(modelData)
                    Keys.onSpacePressed: panel.colorPicked(modelData)
                    MouseArea {
                        anchors.fill: parent
                        enabled: panel.editable
                        cursorShape: Qt.PointingHandCursor
                        onClicked: panel.colorPicked(swatch.modelData)
                    }
                }
            }
            ActionButton {
                text: "Mais cores"
                enabled: panel.editable
                quiet: true
                surfaceColor: panel.surface; hoverColor: panel.raised; borderColor: panel.line
                textColor: panel.accent; accentColor: panel.accent
                onClicked: panel.pickCustomColor()
            }
            Item { Layout.fillWidth: true }
            AppSwitch {
                text: "Nome no cursor"
                checked: panel.showName
                enabled: panel.editable
                accentColor: panel.accent
                trackColor: panel.line
                textColor: panel.ink
                onToggled: panel.showNameEdited(checked)
            }
        }
        CursorPreview {
            Layout.fillWidth: true
            appearance: panel.values
            cursorColor: panel.cursorColor
            cursorName: panel.cursorName
            showName: panel.showName
            dark: panel.dark
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 9
            Text { text: "Presets"; color: panel.muted; font.pixelSize: 12; Layout.preferredWidth: 54 }
            Repeater {
                model: ["Padrão", "Discreto", "Destaque", "Precisão"]
                delegate: ActionButton {
                    required property int index
                    required property string modelData
                    text: modelData
                    enabled: panel.editable
                    surfaceColor: panel.surface
                    hoverColor: panel.raised
                    borderColor: panel.line
                    textColor: panel.ink
                    accentColor: panel.accent
                    onClicked: panel.usePreset(index)
                    Accessible.name: "Aplicar preset " + modelData
                }
            }
            Item { Layout.fillWidth: true }
        }
        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: panel.line }
        GridLayout {
            Layout.fillWidth: true
            columns: width >= 720 ? 2 : 1
            columnSpacing: 22
            rowSpacing: 8
            AppearanceSlider {
                Layout.fillWidth: true
                label: "Tamanho"
                from: 50; to: 200; value: Number(panel.values.scale)
                ink: panel.ink; muted: panel.muted; accent: panel.accent; track: panel.line
                editable: panel.editable
                onEdited: value => panel.edit("scale", value)
            }
            AppearanceSlider {
                Layout.fillWidth: true
                label: "Opacidade"
                from: 20; to: 100; value: Number(panel.values.opacity)
                ink: panel.ink; muted: panel.muted; accent: panel.accent; track: panel.line
                editable: panel.editable
                onEdited: value => panel.edit("opacity", value)
            }
            AppearanceSlider {
                Layout.fillWidth: true
                label: "Contorno"
                from: 0; to: 4; value: Number(panel.values.outlineWidth); suffix: " px"
                ink: panel.ink; muted: panel.muted; accent: panel.accent; track: panel.line
                editable: panel.editable
                onEdited: value => panel.edit("outlineWidth", value)
            }
            RowLayout {
                Layout.fillWidth: true
                Text { text: "Cor do contorno"; color: panel.ink; font.pixelSize: 12; Layout.preferredWidth: 100 }
                AppTextField {
                    id: outlineColorField
                    Layout.fillWidth: true
                    text: String(panel.values.outlineColor)
                    maximumLength: 7
                    placeholderText: "#RRGGBB"
                    enabled: panel.editable
                    surfaceColor: panel.surface; borderColor: acceptableInput ? panel.line : "#d75f69"
                    textColor: panel.ink; mutedColor: panel.muted; accentColor: panel.accent
                    validator: RegularExpressionValidator { regularExpression: /^#[0-9a-fA-F]{6}$/ }
                    onTextEdited: panel.edit("outlineColor", text)
                    Accessible.name: "Cor do contorno hexadecimal"
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Text { text: "Estilo"; color: panel.ink; font.pixelSize: 12; Layout.preferredWidth: 92 }
                AppComboBox {
                    Layout.fillWidth: true
                    model: ["Clássico", "Compacto", "Precisão"]
                    currentIndex: Number(panel.values.style)
                    enabled: panel.editable
                    surfaceColor: panel.surface; hoverColor: panel.raised; borderColor: panel.line
                    textColor: panel.ink; mutedColor: panel.muted; accentColor: panel.accent
                    onActivated: panel.edit("style", currentIndex)
                    Accessible.name: "Estilo do cursor"
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Text { text: "Nome ao lado"; color: panel.ink; font.pixelSize: 12; Layout.preferredWidth: 100 }
                AppComboBox {
                    Layout.fillWidth: true
                    model: ["Automático", "Direita", "Esquerda", "Acima", "Abaixo"]
                    currentIndex: Number(panel.values.namePosition)
                    enabled: panel.editable && panel.showName
                    surfaceColor: panel.surface; hoverColor: panel.raised; borderColor: panel.line
                    textColor: panel.ink; mutedColor: panel.muted; accentColor: panel.accent
                    onActivated: panel.edit("namePosition", currentIndex)
                    Accessible.name: "Posição do nome do mouse"
                }
            }
            AppearanceSlider {
                Layout.fillWidth: true
                label: "Tamanho nome"
                from: 10; to: 24; value: Number(panel.values.nameSize); suffix: " px"
                ink: panel.ink; muted: panel.muted; accent: panel.accent; track: panel.line
                editable: panel.editable && panel.showName
                onEdited: value => panel.edit("nameSize", value)
            }
            AppearanceSlider {
                Layout.fillWidth: true
                label: "Opac. nome"
                from: 25; to: 100; value: Number(panel.values.nameOpacity)
                ink: panel.ink; muted: panel.muted; accent: panel.accent; track: panel.line
                editable: panel.editable && panel.showName
                onEdited: value => panel.edit("nameOpacity", value)
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 20
            AppSwitch {
                text: "Sombra"
                checked: Boolean(panel.values.shadow)
                enabled: panel.editable
                accentColor: panel.accent; trackColor: panel.line; textColor: panel.ink
                onToggled: panel.edit("shadow", checked)
            }
            AppSwitch {
                text: "Destaque ao clicar"
                checked: Boolean(panel.values.clickHighlight)
                enabled: panel.editable
                accentColor: panel.accent; trackColor: panel.line; textColor: panel.ink
                onToggled: panel.edit("clickHighlight", checked)
            }
            Item { Layout.fillWidth: true }
            ActionButton {
                text: "Restaurar aparência"
                enabled: panel.editable
                surfaceColor: panel.surface; hoverColor: panel.raised; borderColor: panel.line
                textColor: panel.muted; accentColor: panel.accent
                onClicked: panel.restoreRequested()
                Accessible.description: "Restaura a cor, o nome junto ao cursor e os demais ajustes de aparência. Mantém o apelido e as telas permitidas."
            }
        }
    }
    property bool valid: /^#[0-9A-Fa-f]{6}$/.test(String(values.outlineColor))
}
