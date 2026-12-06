pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import MouseSplit

Item {
    id: diagnostics
    required property QtBridge mouseSplit
    required property Design design
    required property Item popupHost

    function monitorNumber(index) {
        return index < 0 ? "Sem tela" : "Tela " + (index + 1)
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 16
        RowLayout {
            Layout.fillWidth: true
            Text {
                text: "Diagnóstico"
                color: diagnostics.design.ink
                font.pixelSize: 21
                font.weight: Font.DemiBold
            }
            Item { Layout.fillWidth: true }
            ActionButton {
                objectName: "inventoryButton"
                text: "Inventário"
                surfaceColor: diagnostics.design.surface
                hoverColor: diagnostics.design.raised
                borderColor: diagnostics.design.stroke
                textColor: diagnostics.design.ink
                onClicked: inventoryPopup.open()
            }
            ActionButton {
                objectName: "refreshButton"
                text: "Atualizar"
                enabled: !diagnostics.mouseSplit.running
                surfaceColor: diagnostics.design.surface
                hoverColor: diagnostics.design.raised
                borderColor: diagnostics.design.stroke
                textColor: diagnostics.design.ink
                onClicked: diagnostics.mouseSplit.refresh()
            }
            ActionButton {
                objectName: "exportButton"
                text: "Exportar CSV"
                surfaceColor: diagnostics.design.surface
                hoverColor: diagnostics.design.raised
                borderColor: diagnostics.design.stroke
                textColor: diagnostics.design.ink
                onClicked: diagnostics.mouseSplit.exportCsv()
            }
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 90
            radius: 15
            color: diagnostics.design.surface
            border.color: diagnostics.design.stroke
            Column {
                anchors.fill: parent
                anchors.margins: 17
                spacing: 8
                Text {
                    text: "Desktop de entrada"
                    color: diagnostics.design.ink
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }
                Text {
                    width: parent.width
                    text: diagnostics.mouseSplit.desktop
                    wrapMode: Text.Wrap
                    color: diagnostics.design.secondaryInk
                    font.pixelSize: 11
                    maximumLineCount: 3
                    elide: Text.ElideRight
                }
            }
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: 15
            color: diagnostics.design.surface
            border.color: diagnostics.design.stroke
            RowLayout {
                anchors.fill: parent
                anchors.margins: 18
                spacing: 18
                ScrollView {
                    id: validationScroll
                    Layout.fillWidth: true
                    Layout.preferredWidth: 350
                    Layout.fillHeight: true
                    clip: true
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    ScrollBar.vertical.policy: diagnostics.popupHost.height < 700 ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded
                    ColumnLayout {
                        width: Math.max(0, validationScroll.availableWidth - 15)
                        spacing: 10
                        Text {
                            text: "Validação assistida"
                            color: diagnostics.design.ink
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                        }
                        AppComboBox {
                            objectName: "stepSelector"
                            Layout.fillWidth: true
                            model: diagnostics.mouseSplit.steps
                            currentIndex: diagnostics.mouseSplit.stepIndex
                            surfaceColor: diagnostics.design.surface
                            hoverColor: diagnostics.design.raised
                            borderColor: diagnostics.design.stroke
                            textColor: diagnostics.design.ink
                            mutedColor: diagnostics.design.secondaryInk
                            accentColor: diagnostics.design.primary
                            onActivated: diagnostics.mouseSplit.selectStep(currentIndex)
                            Accessible.name: "Etapa de teste"
                        }
                        Text {
                            Layout.fillWidth: true
                            Layout.minimumHeight: 42
                            text: diagnostics.mouseSplit.stepInstructions
                            wrapMode: Text.Wrap
                            color: diagnostics.design.secondaryInk
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                        RowLayout {
                            ActionButton {
                                text: "Marcar início"
                                surfaceColor: diagnostics.design.surface
                                hoverColor: diagnostics.design.raised
                                borderColor: diagnostics.design.stroke
                                textColor: diagnostics.design.ink
                                onClicked: diagnostics.mouseSplit.beginStep()
                            }
                            Text {
                                Layout.fillWidth: true
                                text: diagnostics.mouseSplit.stepResult
                                wrapMode: Text.Wrap
                                color: diagnostics.design.secondaryInk
                                font.pixelSize: 12
                            }
                        }
                        Flow {
                            Layout.fillWidth: true
                            spacing: 6
                            ActionButton {
                                text: "Aprovado"
                                surfaceColor: diagnostics.design.surface
                                hoverColor: diagnostics.design.raised
                                borderColor: diagnostics.design.stroke
                                textColor: diagnostics.design.success
                                onClicked: diagnostics.mouseSplit.setVerdict("Aprovado")
                            }
                            ActionButton {
                                text: "Reprovado"
                                surfaceColor: diagnostics.design.surface
                                hoverColor: diagnostics.design.raised
                                borderColor: diagnostics.design.stroke
                                textColor: diagnostics.design.danger
                                onClicked: diagnostics.mouseSplit.setVerdict("Reprovado")
                            }
                            ActionButton {
                                text: "Bloqueado"
                                surfaceColor: diagnostics.design.surface
                                hoverColor: diagnostics.design.raised
                                borderColor: diagnostics.design.stroke
                                textColor: diagnostics.design.ink
                                onClicked: diagnostics.mouseSplit.setVerdict("Bloqueado")
                            }
                        }
                        Text {
                            Layout.fillWidth: true
                            text: diagnostics.mouseSplit.metrics
                            color: diagnostics.design.secondaryInk
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                        }
                    }
                }
                Rectangle { Layout.fillHeight: true; Layout.preferredWidth: 1; color: diagnostics.design.stroke }
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 420
                    Layout.fillHeight: true
                    spacing: 9
                    Text {
                        text: "Eventos recentes"
                        color: diagnostics.design.ink
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                    }
                    Text {
                        visible: diagnostics.mouseSplit.events.length === 0
                        text: "Os eventos aparecem durante uma sessão."
                        color: diagnostics.design.secondaryInk
                        font.pixelSize: 12
                    }
                    ListView {
                        id: diagnosticEvents
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        model: diagnostics.mouseSplit.events
                        delegate: Text {
                            id: eventLine
                            required property string modelData
                            width: diagnosticEvents.width
                            text: eventLine.modelData
                            color: diagnostics.design.secondaryInk
                            font.pixelSize: 11
                            font.family: "Consolas"
                            wrapMode: Text.WrapAnywhere
                            topPadding: 5
                            bottomPadding: 5
                        }
                        onCountChanged: positionViewAtEnd()
                    }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Text {
                text: "Ctrl + Alt + F10 restaura a entrada"
                color: diagnostics.design.secondaryInk
                font.pixelSize: 12
                Layout.fillWidth: true
            }
            AppComboBox {
                id: diagnosticMode
                model: ["Prévia visual", "Supressão · 10 s", "Separar mouses · 60 s"]
                enabled: !diagnostics.mouseSplit.running
                Layout.preferredWidth: 180
                surfaceColor: diagnostics.design.surface
                hoverColor: diagnostics.design.raised
                borderColor: diagnostics.design.stroke
                textColor: diagnostics.design.ink
                mutedColor: diagnostics.design.secondaryInk
                accentColor: diagnostics.design.primary
                Accessible.name: "Modo de teste"
            }
            ActionButton {
                text: diagnostics.mouseSplit.running ? "Parar e restaurar" : "Iniciar teste"
                prominent: !diagnostics.mouseSplit.running
                accentColor: diagnostics.design.primary
                surfaceColor: diagnostics.design.surface
                hoverColor: diagnostics.design.raised
                borderColor: diagnostics.design.stroke
                textColor: diagnostics.design.ink
                onClicked: {
                    if (diagnostics.mouseSplit.running) diagnostics.mouseSplit.stopSession()
                    else diagnostics.mouseSplit.startSession(diagnosticMode.currentIndex)
                }
            }
        }
    }

    Popup {
        id: inventoryPopup
        objectName: "inventoryPopup"
        parent: diagnostics.popupHost
        x: (diagnostics.popupHost.width - width) / 2
        y: (diagnostics.popupHost.height - height) / 2
        width: Math.min(720, diagnostics.popupHost.width - 48)
        height: Math.min(535, diagnostics.popupHost.height - 48)
        modal: true
        focus: true
        padding: 22
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        background: Rectangle {
            radius: 16
            color: diagnostics.design.surface
            border.color: diagnostics.design.stroke
        }
        contentItem: ColumnLayout {
            spacing: 14
            RowLayout {
                Layout.fillWidth: true
                Text {
                    text: "Inventário técnico"
                    color: diagnostics.design.ink
                    font.pixelSize: 17
                    font.weight: Font.DemiBold
                }
                Item { Layout.fillWidth: true }
                ActionButton {
                    text: "Fechar"
                    quiet: true
                    surfaceColor: diagnostics.design.surface
                    hoverColor: diagnostics.design.raised
                    borderColor: diagnostics.design.stroke
                    textColor: diagnostics.design.secondaryInk
                    onClicked: inventoryPopup.close()
                }
            }
            ScrollView {
                id: inventoryScroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                ColumnLayout {
                    width: Math.max(0, inventoryScroll.availableWidth - 12)
                    spacing: 10
                    Text {
                        text: "Entradas de mouse"
                        color: diagnostics.design.ink
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                    }
                    Repeater {
                        model: diagnostics.mouseSplit.devices
                        delegate: ColumnLayout {
                            id: inventoryMouse
                            required property string name
                            required property string position
                            required property string details
                            required property int monitorIndex
                            required property var movements
                            required property var buttons
                            required property var wheels
                            Layout.fillWidth: true
                            spacing: 3
                            Text {
                                text: inventoryMouse.name + "  ·  " + diagnostics.monitorNumber(inventoryMouse.monitorIndex) +
                                      "  ·  " + inventoryMouse.position
                                color: diagnostics.design.ink
                                font.pixelSize: 12
                            }
                            Text {
                                Layout.fillWidth: true
                                text: inventoryMouse.details + "  ·  Mov. " + inventoryMouse.movements +
                                      "  Bot. " + inventoryMouse.buttons + "  Roda " + inventoryMouse.wheels
                                color: diagnostics.design.secondaryInk
                                font.pixelSize: 11
                                wrapMode: Text.WrapAnywhere
                            }
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 1
                                color: diagnostics.design.stroke
                            }
                        }
                    }
                    Text {
                        Layout.topMargin: 8
                        text: "Monitores"
                        color: diagnostics.design.ink
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                    }
                    Repeater {
                        model: diagnostics.mouseSplit.monitors
                        delegate: Text {
                            required property var modelData
                            Layout.fillWidth: true
                            text: "Tela " + (modelData.index + 1) + "  ·  " +
                                  modelData.resolution + "  ·  " +
                                  modelData.x + ", " + modelData.y +
                                  (modelData.scale ? "  ·  " + modelData.scale : "") +
                                  (modelData.primary ? "  ·  principal" : "")
                            color: diagnostics.design.secondaryInk
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }
        }
    }
}
