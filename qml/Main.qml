pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import MouseSplit

ApplicationWindow {
    id: root
    objectName: "mouseSplitWindow"
    width: 1040
    height: 744
    minimumWidth: 780
    minimumHeight: 600
    visible: true
    title: "MouseSplit"
    font.family: "Segoe UI"

    required property QtBridge mouseSplit
    component DeviceDrag: Rectangle {
        required property string deviceId
    }
    property int page: 0
    property string selectedDeviceId: ""
    property int selectedSettingsMouse: 0
    property string settingsDeviceId: ""
    property var settingsAllowedMonitors: []
    property color canvas: root.mouseSplit.dark ? "#12151c" : "#f7f8fa"
    property color surface: root.mouseSplit.dark ? "#1c202a" : "#ffffff"
    property color surfaceRaised: root.mouseSplit.dark ? "#252a36" : "#f1f3f7"
    property color ink: root.mouseSplit.dark ? "#f6f7fb" : "#252a36"
    property color muted: root.mouseSplit.dark ? "#a8afc1" : "#6d7482"
    property color line: root.mouseSplit.dark ? "#353b4a" : "#e4e7ed"
    property color accent: "#5664de"
    property color accentInk: root.mouseSplit.dark ? "#aeb6ff" : "#4150bd"
    property color accentSoft: root.mouseSplit.dark ? "#303656" : "#e9ebff"
    property color green: root.mouseSplit.dark ? "#78d2ac" : "#16865b"
    property color red: "#d75f69"
    property var monitors: root.mouseSplit.monitors
    property var displayBounds: monitorBounds(monitors)
    property bool previewReady: {
        const revision = root.mouseSplit.deviceRevision
        if (root.mouseSplit.deviceCount < 1 || root.monitors.length < 1)
            return false
        for (let i = 0; i < root.mouseSplit.deviceCount; ++i) {
            const device = root.mouseSplit.deviceAt(i)
            if (!device || !device.accessReady)
                return false
        }
        return true
    }
    property bool splitReady: root.previewReady && root.mouseSplit.deviceCount >= 2

    color: canvas
    onPageChanged: root.mouseSplit.setDiagnosticsVisible(page === 2)
    Shortcut {
        sequence: "Esc"
        enabled: root.mouseSplit.running
        onActivated: root.mouseSplit.stopSession()
    }

    function monitorBounds(list) {
        if (!list || !list.length)
            return { x: 0, y: 0, width: 1, height: 1 }
        var left = list[0].x
        var top = list[0].y
        var right = list[0].x + list[0].width
        var bottom = list[0].y + list[0].height
        for (let i = 1; i < list.length; ++i) {
            left = Math.min(left, list[i].x)
            top = Math.min(top, list[i].y)
            right = Math.max(right, list[i].x + list[i].width)
            bottom = Math.max(bottom, list[i].y + list[i].height)
        }
        return { x: left, y: top, width: Math.max(1, right - left), height: Math.max(1, bottom - top) }
    }

    function monitorNumber(index) {
        return index < 0 ? "Sem tela" : "Tela " + (index + 1)
    }

    function currentMouseId() {
        var device = root.mouseSplit.deviceAt(selectedSettingsMouse)
        return device ? device.deviceId : ""
    }

    function loadMouseSettings() {
        var device = root.mouseSplit.deviceAt(selectedSettingsMouse)
        if (!device || !device.deviceId) {
            settingsDeviceId = ""
            mouseName.text = ""
            mouseSensitivity.text = "100"
            mouseSwap.checked = false
            mouseColor.text = ""
            mouseShowName.checked = false
            mouseAccess.currentIndex = 1
            mouseSingleMonitor.currentIndex = 0
            settingsAllowedMonitors = []
            return
        }
        settingsDeviceId = device.deviceId
        mouseName.text = device.customName || ""
        mouseSensitivity.text = String(device.sensitivity)
        mouseSwap.checked = device.swapButtons
        mouseColor.text = device.customColor || ""
        mouseShowName.checked = device.showName
        mouseAccess.currentIndex = device.accessMode
        mouseSingleMonitor.currentIndex = Math.max(0, device.monitorIndex)
        settingsAllowedMonitors = device.allowedMonitorIndexes || []
    }

    Connections {
        target: root.mouseSplit
        function onDevicesChanged() {
            if (root.selectedSettingsMouse >= root.mouseSplit.deviceCount)
                root.selectedSettingsMouse = Math.max(0, root.mouseSplit.deviceCount - 1)
            var device = root.mouseSplit.deviceAt(root.selectedSettingsMouse)
            if (!device || device.deviceId !== root.settingsDeviceId)
                root.loadMouseSettings()
            var selectedPresent = false
            for (let i = 0; i < root.mouseSplit.deviceCount; ++i) {
                if (root.mouseSplit.deviceAt(i).deviceId === root.selectedDeviceId)
                    selectedPresent = true
            }
            if (!selectedPresent)
                root.selectedDeviceId = ""
        }
        function onPreferencesChanged() { root.loadMouseSettings() }
    }

    Component.onCompleted: loadMouseSettings()

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: root.width < 900 ? 20 : 28
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 55
            spacing: 12

            Rectangle {
                Layout.preferredWidth: 30
                Layout.preferredHeight: 30
                radius: 9
                color: root.accent
                Text {
                    anchors.centerIn: parent
                    text: "◫"
                    font.family: "Segoe UI Symbol"
                    font.pixelSize: 21
                    color: "white"
                }
            }
            Text {
                text: "MouseSplit"
                font.family: "Segoe UI"
                font.pixelSize: 19
                font.weight: Font.DemiBold
                color: root.ink
            }
            Item { Layout.fillWidth: true }
            Rectangle {
                Layout.preferredWidth: Math.min(root.width * 0.47, statusText.implicitWidth + 39)
                Layout.preferredHeight: 31
                radius: 15
                color: root.surface
                border.color: root.line
                border.width: 1
                Row {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 9
                    spacing: 8
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 7
                        height: 7
                        radius: 4
                        color: root.mouseSplit.error ? root.red : root.mouseSplit.running ? root.accent : root.green
                    }
                    Text {
                        id: statusText
                        anchors.verticalCenter: parent.verticalCenter
                        text: root.mouseSplit.status
                        width: parent.width - 15
                        color: root.muted
                        font.pixelSize: 12
                        font.family: "Segoe UI"
                        elide: Text.ElideRight
                    }
                }
                HoverHandler { id: statusHover }
                ToolTip.visible: statusHover.hovered && statusText.truncated
                ToolTip.text: statusText.text
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 16
            Layout.bottomMargin: root.height < 660 ? 17 : 25
            spacing: 6
            Repeater {
                model: ["Início", "Configurações", "Diagnóstico"]
                delegate: ActionButton {
                    required property int index
                    required property string modelData
                    objectName: ["homeTab", "settingsTab", "diagnosticsTab"][index]
                    text: modelData
                    quiet: true
                    textColor: root.page === index ? root.accentInk : root.muted
                    surfaceColor: root.page === index ? root.accentSoft : root.canvas
                    hoverColor: root.surfaceRaised
                    borderColor: root.line
                    accentColor: root.accent
                    onClicked: root.page = index
                }
            }
            Item { Layout.fillWidth: true }
            Text {
                visible: root.page === 0 && root.mouseSplit.deviceCount > 0
                text: root.mouseSplit.deviceCount + (root.mouseSplit.deviceCount === 1 ? " entrada de mouse" : " entradas de mouse")
                color: root.muted
                font.pixelSize: 12
            }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: root.page

            Item {
                ColumnLayout {
                    anchors.fill: parent
                    spacing: root.height < 660 ? 12 : 18

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.minimumHeight: root.height < 660 ? 204 : 222
                        radius: 16
                        color: root.surface
                        border.color: root.line

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 18
                            spacing: 10
                            RowLayout {
                                Layout.fillWidth: true
                                Text {
                                    text: "Monitores"
                                    color: root.ink
                                    font.pixelSize: 17
                                    font.weight: Font.DemiBold
                                }
                                Item { Layout.fillWidth: true }
                                ActionButton {
                                    objectName: "identifyMonitorsButton"
                                    text: "Identificar telas"
                                    surfaceColor: root.surface
                                    hoverColor: root.surfaceRaised
                                    borderColor: root.line
                                    textColor: root.ink
                                    accentColor: root.accent
                                    onClicked: root.mouseSplit.identifyMonitors()
                                }
                            }
                            Text {
                                text: root.mouseSplit.deviceCount ? "Arraste um mouse até uma tela para associá-los." :
                                        "Conecte um mouse para começar."
                                color: root.muted
                                font.pixelSize: 12
                            }
                            Item {
                                id: mapArea
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                Layout.minimumHeight: root.height < 660 ? 92 : 110
                                clip: true

                                property real fittedScale: Math.min(
                                    (width - 32) / root.displayBounds.width,
                                    (height - 28) / root.displayBounds.height)
                                property real mapWidth: root.displayBounds.width * fittedScale
                                property real mapHeight: root.displayBounds.height * fittedScale

                                Rectangle {
                                    anchors.fill: parent
                                    radius: 12
                                    color: root.canvas
                                    border.color: root.line
                                }

                                Repeater {
                                    model: root.monitors
                                    delegate: Rectangle {
                                        id: monitorTile
                                        required property var modelData
                                        property var screen: modelData
                                        objectName: "monitorTile" + screen.index
                                        x: (mapArea.width - mapArea.mapWidth) / 2 +
                                           (screen.x - root.displayBounds.x) * mapArea.fittedScale
                                        y: (mapArea.height - mapArea.mapHeight) / 2 +
                                           (screen.y - root.displayBounds.y) * mapArea.fittedScale
                                        width: Math.max(44, screen.width * mapArea.fittedScale - 5)
                                        height: Math.max(38, screen.height * mapArea.fittedScale - 5)
                                        radius: 10
                                        color: tileDrop.containsDrag ? root.accentSoft :
                                               root.selectedDeviceId !== "" ? root.surface : root.surfaceRaised
                                        border.width: tileDrop.containsDrag ? 2 : 1
                                        border.color: tileDrop.containsDrag ? root.accent : root.line
                                        Behavior on color { ColorAnimation { duration: 140 } }

                                        Column {
                                            anchors.centerIn: parent
                                            width: parent.width - 16
                                            spacing: 5
                                            Text {
                                                width: parent.width
                                                text: "Tela " + (monitorTile.screen.index + 1)
                                                horizontalAlignment: Text.AlignHCenter
                                                color: root.ink
                                                font.pixelSize: 16
                                                font.weight: Font.DemiBold
                                                elide: Text.ElideRight
                                            }
                                            Text {
                                                width: parent.width
                                                visible: monitorTile.height > 70
                                                text: monitorTile.screen.resolution
                                                horizontalAlignment: Text.AlignHCenter
                                                color: root.muted
                                                font.pixelSize: 11
                                                elide: Text.ElideRight
                                            }
                                            Text {
                                                width: parent.width
                                                visible: monitorTile.height > 95
                                                text: monitorTile.screen.primary ? "Principal" : ""
                                                horizontalAlignment: Text.AlignHCenter
                                                color: root.accent
                                                font.pixelSize: 11
                                            }
                                            Row {
                                                anchors.horizontalCenter: parent.horizontalCenter
                                                visible: monitorTile.height > 115
                                                spacing: 5
                                                Repeater {
                                                    model: root.mouseSplit.devices
                                                    delegate: Rectangle {
                                                        required property color accent
                                                        required property var allowedMonitorIndexes
                                                        visible: allowedMonitorIndexes.indexOf(monitorTile.screen.index) >= 0
                                                        width: 8
                                                        height: 8
                                                        radius: 4
                                                        color: accent
                                                    }
                                                }
                                            }
                                        }
                                        DropArea {
                                            id: tileDrop
                                            anchors.fill: parent
                                            enabled: !root.mouseSplit.running
                                            keys: ["mousesplit-device"]
                                            onDropped: function(drop) {
                                                const source = drop.source as DeviceDrag
                                                if (source && source.deviceId) {
                                                    root.mouseSplit.assign(source.deviceId, monitorTile.screen.index)
                                                    root.selectedDeviceId = source.deviceId
                                                    drop.acceptProposedAction()
                                                }
                                            }
                                        }
                                        MouseArea {
                                            anchors.fill: parent
                                            enabled: !root.mouseSplit.running
                                            cursorShape: root.selectedDeviceId ? Qt.PointingHandCursor : Qt.ArrowCursor
                                            onClicked: {
                                                if (root.selectedDeviceId)
                                                    root.mouseSplit.assign(root.selectedDeviceId, monitorTile.screen.index)
                                            }
                                        }
                                        Accessible.role: Accessible.Button
                                        Accessible.name: "Tela " + (screen.index + 1) + ". " +
                                                         (root.selectedDeviceId ? "Associar mouse selecionado" : "Sem mouse selecionado")
                                        activeFocusOnTab: !root.mouseSplit.running
                                        Keys.onReturnPressed: {
                                            if (root.selectedDeviceId)
                                                root.mouseSplit.assign(root.selectedDeviceId, screen.index)
                                        }
                                        Keys.onSpacePressed: {
                                            if (root.selectedDeviceId)
                                                root.mouseSplit.assign(root.selectedDeviceId, screen.index)
                                        }
                                    }
                                }
                                Text {
                                    visible: !root.monitors || root.monitors.length === 0
                                    anchors.centerIn: parent
                                    text: "Nenhum monitor disponível"
                                    color: root.muted
                                    font.pixelSize: 13
                                }
                            }
                        }
                    }

                    Rectangle {
                        id: micePanel
                        readonly property real idealHeight: Math.min(241, Math.max(140, mouseList.contentHeight + 69))
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.minimumHeight: 125
                        Layout.preferredHeight: idealHeight
                        Layout.maximumHeight: idealHeight
                        radius: 16
                        color: root.surface
                        border.color: root.line

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 18
                            spacing: 9
                            RowLayout {
                                Layout.fillWidth: true
                                Text {
                                    text: "Mouses"
                                    color: root.ink
                                    font.pixelSize: 17
                                    font.weight: Font.DemiBold
                                }
                                Item { Layout.fillWidth: true }
                                Text {
                                    text: root.selectedDeviceId ? "Selecione uma tela para associar" :
                                          "Mova cada mouse para identificá-lo"
                                    color: root.muted
                                    font.pixelSize: 12
                                }
                            }
                            ListView {
                                id: mouseList
                                objectName: "mouseList"
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                clip: true
                                model: root.mouseSplit.devices
                                spacing: 4
                                ScrollBar.vertical: ScrollBar {
                                    policy: ScrollBar.AsNeeded
                                    active: mouseList.contentHeight > mouseList.height
                                }
                                delegate: Item {
                                    id: deviceRow
                                    required property string deviceId
                                    required property string name
                                    required property int monitorIndex
                                    required property bool assigned
                                    required property string accessSummary
                                    required property color accent
                                    required property bool active
                                    required property bool identified
                                    width: mouseList.width
                                    height: 43
                                    DeviceDrag {
                                        id: rowFace
                                        objectName: "mouseRow-" + deviceRow.deviceId
                                        deviceId: deviceRow.deviceId
                                        width: deviceRow.width
                                        height: 41
                                        radius: 9
                                        color: root.selectedDeviceId === deviceId ? root.accentSoft :
                                               deviceRow.active ? root.surfaceRaised : root.surface
                                        border.width: root.selectedDeviceId === deviceId ? 1 : 0
                                        border.color: root.accent
                                        z: pick.drag.active ? 9 : 0
                                        Drag.active: pick.drag.active
                                        Drag.source: rowFace
                                        Drag.keys: ["mousesplit-device"]
                                        Drag.hotSpot.x: Math.min(70, width / 2)
                                        Drag.hotSpot.y: height / 2
                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 12
                                            anchors.rightMargin: 13
                                            spacing: 11
                                            Rectangle {
                                                Layout.preferredWidth: 23
                                                Layout.preferredHeight: 29
                                                radius: 11
                                                color: root.surface
                                                border.width: 1.5
                                                border.color: deviceRow.accent
                                                Rectangle {
                                                    anchors.horizontalCenter: parent.horizontalCenter
                                                    anchors.top: parent.top
                                                    anchors.topMargin: 3
                                                    width: 1
                                                    height: 9
                                                    color: deviceRow.accent
                                                }
                                            }
                                            Text {
                                                text: deviceRow.name
                                                Layout.fillWidth: true
                                                color: root.ink
                                                font.pixelSize: 13
                                                font.weight: Font.Medium
                                                elide: Text.ElideRight
                                            }
                                            Text {
                                                text: deviceRow.active ? "●  Em uso" :
                                                      deviceRow.identified ? "Identificado" : "Conectado"
                                                color: deviceRow.active ? root.green : root.muted
                                                font.pixelSize: 11
                                            }
                                            Text {
                                                text: deviceRow.accessSummary
                                                color: root.muted
                                                font.pixelSize: 12
                                                Layout.preferredWidth: 139
                                                horizontalAlignment: Text.AlignRight
                                            }
                                        }
                                        MouseArea {
                                            id: pick
                                            anchors.fill: parent
                                            cursorShape: Qt.OpenHandCursor
                                            drag.target: root.mouseSplit.running ? null : rowFace
                                            drag.threshold: 7
                                            onPressed: root.selectedDeviceId = rowFace.deviceId
                                            onReleased: {
                                                if (drag.active)
                                                    rowFace.Drag.drop()
                                                rowFace.x = 0
                                                rowFace.y = 0
                                            }
                                        }
                                    }
                                    Accessible.role: Accessible.ListItem
                                    Accessible.name: name + ", " + accessSummary
                                    activeFocusOnTab: true
                                    Keys.onReturnPressed: root.selectedDeviceId = deviceId
                                    Keys.onSpacePressed: root.selectedDeviceId = deviceId
                                }
                            }
                            Text {
                                visible: root.mouseSplit.deviceCount === 0
                                text: "Os dispositivos aparecerão aqui ao serem conectados."
                                color: root.muted
                                font.pixelSize: 12
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 48
                        spacing: 10
                        Text {
                            text: root.mouseSplit.running ? "Teste ativo · Esc restaura a entrada" :
                                  root.splitReady ? "Prévia: cliques pelo cursor do Windows.\nSeparar: teste experimental de 60 s; interações alternadas." :
                                  "Conecte dois mouses e verifique as telas permitidas.\nPrévia: cliques pelo cursor do Windows."
                            color: root.muted
                            font.pixelSize: 12
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }
                        ActionButton {
                            objectName: "splitSessionButton"
                            text: "Separar mouses"
                            prominent: true
                            accentColor: root.accent
                            surfaceColor: root.surface
                            hoverColor: root.surfaceRaised
                            borderColor: root.line
                            textColor: root.ink
                            enabled: !root.mouseSplit.running && root.splitReady
                            Accessible.name: "Separar mouses, teste experimental de 60 segundos"
                            Accessible.description: "As interações usam o cursor nativo alternadamente. Cliques simultâneos podem ser descartados."
                            onClicked: root.mouseSplit.startSession(2)
                        }
                        ActionButton {
                            objectName: "startStopButton"
                            text: root.mouseSplit.running ? "Parar e restaurar" : "Prévia visual"
                            prominent: false
                            accentColor: root.accent
                            surfaceColor: root.surface
                            hoverColor: root.surfaceRaised
                            borderColor: root.line
                            textColor: root.ink
                            enabled: root.mouseSplit.running || root.previewReady
                            Accessible.description: root.mouseSplit.running ? "Restaura imediatamente a entrada nativa" :
                                                    "Desenha os cursores. Os cliques continuam no cursor do Windows."
                            onClicked: {
                                if (root.mouseSplit.running) root.mouseSplit.stopSession()
                                else root.mouseSplit.startSession(0)
                            }
                        }
                    }
                }
            }

            ScrollView {
                id: settingsScroll
                clip: true
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                ScrollBar.vertical.policy: ScrollBar.AsNeeded
                ColumnLayout {
                    width: Math.max(0, settingsScroll.availableWidth - 12)
                    spacing: 18
                    Text {
                        text: "Configurações"
                        color: root.ink
                        font.pixelSize: 21
                        font.weight: Font.DemiBold
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 156
                        radius: 16
                        color: root.surface
                        border.color: root.line
                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 22
                            spacing: 10
                            Text {
                                text: "Perfil"
                                color: root.ink
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                            }
                            RowLayout {
                                AppComboBox {
                                    id: profiles
                                    Layout.fillWidth: true
                                    model: root.mouseSplit.profiles
                                    currentIndex: root.mouseSplit.profileIndex
                                    enabled: !root.mouseSplit.running
                                    surfaceColor: root.surface
                                    hoverColor: root.surfaceRaised
                                    borderColor: root.line
                                    textColor: root.ink
                                    mutedColor: root.muted
                                    accentColor: root.accent
                                    onActivated: root.mouseSplit.selectProfile(currentIndex)
                                    onCurrentIndexChanged: profileName.text = currentText
                                    Accessible.name: "Perfil ativo"
                                }
                                ActionButton {
                                    text: "Novo"
                                    enabled: !root.mouseSplit.running
                                    surfaceColor: root.surface
                                    hoverColor: root.surfaceRaised
                                    borderColor: root.line
                                    textColor: root.ink
                                    onClicked: root.mouseSplit.addProfile("Novo perfil")
                                }
                                ActionButton {
                                    text: "Excluir"
                                    enabled: !root.mouseSplit.running && root.mouseSplit.profiles.length > 1
                                    surfaceColor: root.surface
                                    hoverColor: root.surfaceRaised
                                    borderColor: root.line
                                    textColor: root.ink
                                    onClicked: root.mouseSplit.deleteProfile()
                                }
                            }
                            RowLayout {
                                AppTextField {
                                    id: profileName
                                    Layout.fillWidth: true
                                    placeholderText: "Nome do perfil"
                                    text: profiles.currentText
                                    enabled: !root.mouseSplit.running
                                    surfaceColor: root.surface
                                    borderColor: root.line
                                    textColor: root.ink
                                    mutedColor: root.muted
                                    accentColor: root.accent
                                    Accessible.name: "Novo nome do perfil"
                                }
                                ActionButton {
                                    text: "Renomear"
                                    enabled: !root.mouseSplit.running && profileName.text.length > 0
                                    surfaceColor: root.surface
                                    hoverColor: root.surfaceRaised
                                    borderColor: root.line
                                    textColor: root.ink
                                    onClicked: root.mouseSplit.renameProfile(profileName.text)
                                }
                            }
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.max(350, 320 +
                            (mouseAccess.currentIndex === 2 ? root.monitors.length * 34 : 0))
                        radius: 16
                        color: root.surface
                        border.color: root.line
                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 22
                            spacing: 12
                            Text {
                                text: "Por mouse"
                                color: root.ink
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                            }
                            AppComboBox {
                                id: settingsMouse
                                objectName: "settingsMouse"
                                Layout.preferredWidth: 250
                                model: root.mouseSplit.devices
                                textRole: "name"
                                valueRole: "deviceId"
                                enabled: !root.mouseSplit.running && root.mouseSplit.deviceCount > 0
                                currentIndex: root.selectedSettingsMouse
                                surfaceColor: root.surface
                                hoverColor: root.surfaceRaised
                                borderColor: root.line
                                textColor: root.ink
                                mutedColor: root.muted
                                accentColor: root.accent
                                onActivated: {
                                    root.selectedSettingsMouse = currentIndex
                                    root.loadMouseSettings()
                                }
                                Accessible.name: "Mouse a configurar"
                            }
                            Text {
                                text: "Telas permitidas"
                                color: root.muted
                                font.pixelSize: 12
                            }
                            AppComboBox {
                                id: mouseAccess
                                objectName: "mouseAccess"
                                Layout.preferredWidth: 250
                                model: ["Uma tela", "Todas as telas", "Escolher telas"]
                                enabled: !root.mouseSplit.running && root.mouseSplit.deviceCount > 0
                                surfaceColor: root.surface
                                hoverColor: root.surfaceRaised
                                borderColor: root.line
                                textColor: root.ink
                                mutedColor: root.muted
                                accentColor: root.accent
                                Accessible.name: "Acesso do mouse às telas"
                            }
                            AppComboBox {
                                id: mouseSingleMonitor
                                Layout.preferredWidth: 250
                                model: root.monitors
                                textRole: "name"
                                visible: mouseAccess.currentIndex === 0
                                enabled: !root.mouseSplit.running && root.monitors.length > 0
                                surfaceColor: root.surface
                                hoverColor: root.surfaceRaised
                                borderColor: root.line
                                textColor: root.ink
                                mutedColor: root.muted
                                accentColor: root.accent
                                Accessible.name: "Tela exclusiva deste mouse"
                            }
                            Flow {
                                Layout.fillWidth: true
                                Layout.preferredHeight: implicitHeight
                                spacing: 12
                                visible: mouseAccess.currentIndex === 2
                                Repeater {
                                    model: root.monitors
                                    delegate: AppSwitch {
                                        required property var modelData
                                        property var screen: modelData
                                        text: "Tela " + (screen.index + 1)
                                        checked: root.settingsAllowedMonitors.indexOf(screen.index) >= 0
                                        enabled: !root.mouseSplit.running
                                        accentColor: root.accent
                                        trackColor: root.line
                                        textColor: root.ink
                                        onToggled: {
                                            let next = root.settingsAllowedMonitors.slice()
                                            const at = next.indexOf(screen.index)
                                            if (checked && at < 0) next.push(screen.index)
                                            else if (!checked && at >= 0) next.splice(at, 1)
                                            root.settingsAllowedMonitors = next
                                        }
                                        Accessible.name: "Permitir mouse na tela " + (screen.index + 1)
                                    }
                                }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 12
                                AppTextField {
                                    id: mouseName
                                    Layout.fillWidth: true
                                    placeholderText: "Nome do mouse"
                                    enabled: !root.mouseSplit.running && root.mouseSplit.deviceCount > 0
                                    surfaceColor: root.surface
                                    borderColor: root.line
                                    textColor: root.ink
                                    mutedColor: root.muted
                                    accentColor: root.accent
                                    Accessible.name: "Nome personalizado do mouse"
                                }
                                Text {
                                    text: "Sensibilidade"
                                    color: root.muted
                                    font.pixelSize: 12
                                }
                                AppTextField {
                                    id: mouseSensitivity
                                    text: "100"
                                    validator: IntValidator { bottom: 25; top: 400 }
                                    inputMethodHints: Qt.ImhDigitsOnly
                                    enabled: !root.mouseSplit.running && root.mouseSplit.deviceCount > 0
                                    Layout.preferredWidth: 85
                                    surfaceColor: root.surface
                                    borderColor: root.line
                                    textColor: root.ink
                                    mutedColor: root.muted
                                    accentColor: root.accent
                                    Accessible.name: "Sensibilidade local em porcentagem"
                                }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 12
                                AppSwitch {
                                    id: mouseSwap
                                    text: "Inverter botões"
                                    enabled: !root.mouseSplit.running && root.mouseSplit.deviceCount > 0
                                    accentColor: root.accent
                                    trackColor: root.line
                                    textColor: root.ink
                                    Accessible.name: text
                                }
                                AppSwitch {
                                    id: mouseShowName
                                    text: "Nome no cursor"
                                    enabled: !root.mouseSplit.running && root.mouseSplit.deviceCount > 0
                                    accentColor: root.accent
                                    trackColor: root.line
                                    textColor: root.ink
                                    Accessible.name: text
                                }
                                AppTextField {
                                    id: mouseColor
                                    Layout.preferredWidth: 170
                                    placeholderText: "Cor #RRGGBB"
                                    enabled: !root.mouseSplit.running && root.mouseSplit.deviceCount > 0
                                    maximumLength: 7
                                    surfaceColor: root.surface
                                    borderColor: root.line
                                    textColor: root.ink
                                    mutedColor: root.muted
                                    accentColor: root.accent
                                    Accessible.name: "Cor personalizada do cursor em hexadecimal"
                                }
                                ActionButton {
                                    text: "Escolher cor"
                                    enabled: !root.mouseSplit.running && root.mouseSplit.deviceCount > 0
                                    surfaceColor: root.surface
                                    hoverColor: root.surfaceRaised
                                    borderColor: root.line
                                    textColor: root.ink
                                    onClicked: mouseColor.text = root.mouseSplit.chooseColor(mouseColor.text)
                                }
                                Item { Layout.fillWidth: true }
                                ActionButton {
                                    text: "Salvar mouse"
                                    prominent: true
                                    accentColor: root.accent
                                    enabled: !root.mouseSplit.running && root.mouseSplit.deviceCount > 0 &&
                                             mouseSensitivity.acceptableInput &&
                                             (mouseColor.text.length === 0 || /^#[0-9A-Fa-f]{6}$/.test(mouseColor.text)) &&
                                             (mouseAccess.currentIndex !== 2 || root.settingsAllowedMonitors.length > 0)
                                    onClicked: root.mouseSplit.saveDevice(root.currentMouseId(),
                                                                      mouseName.text,
                                                                      Number(mouseSensitivity.text),
                                                                      mouseSwap.checked,
                                                                      mouseColor.text,
                                                                      mouseShowName.checked,
                                                                      mouseAccess.currentIndex,
                                                                      root.settingsAllowedMonitors,
                                                                      mouseSingleMonitor.currentIndex)
                                }
                            }
                            Text {
                                text: root.mouseSplit.running ? "Pare a sessão para alterar este mouse."
                                                              : "Arrastar um mouse até uma tela define acesso só a ela. A sensibilidade vale apenas no MouseSplit."
                                color: root.muted
                                font.pixelSize: 11
                            }
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 132
                        radius: 16
                        color: root.surface
                        border.color: root.line
                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 22
                            spacing: 8
                            Text {
                                text: "Aplicativo"
                                color: root.ink
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                Text {
                                    text: "Tema"
                                    color: root.muted
                                    font.pixelSize: 13
                                }
                                Item { Layout.fillWidth: true }
                                AppComboBox {
                                    id: themeSelector
                                    Layout.preferredWidth: 180
                                    model: ["Do sistema", "Claro", "Escuro"]
                                    currentIndex: root.mouseSplit.theme
                                    surfaceColor: root.surface
                                    hoverColor: root.surfaceRaised
                                    borderColor: root.line
                                    textColor: root.ink
                                    mutedColor: root.muted
                                    accentColor: root.accent
                                    onActivated: root.mouseSplit.setTheme(currentIndex)
                                    Accessible.name: "Tema"
                                }
                            }
                            RowLayout {
                                Text {
                                    text: "Iniciar com o Windows"
                                    color: root.muted
                                    font.pixelSize: 13
                                    Layout.fillWidth: true
                                }
                                AppSwitch {
                                    checked: root.mouseSplit.autoStart
                                    accentColor: root.accent
                                    trackColor: root.line
                                    textColor: root.ink
                                    onToggled: root.mouseSplit.setAutoStart(checked)
                                    Accessible.name: "Iniciar com o Windows"
                                }
                            }
                        }
                    }
                    Item { Layout.preferredHeight: 12 }
                }
            }

            Item {
                ColumnLayout {
                    anchors.fill: parent
                    spacing: 16
                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            text: "Diagnóstico"
                            color: root.ink
                            font.pixelSize: 21
                            font.weight: Font.DemiBold
                        }
                        Item { Layout.fillWidth: true }
                        ActionButton {
                            objectName: "inventoryButton"
                            text: "Inventário"
                            surfaceColor: root.surface
                            hoverColor: root.surfaceRaised
                            borderColor: root.line
                            textColor: root.ink
                            onClicked: inventoryPopup.open()
                        }
                        ActionButton {
                            objectName: "refreshButton"
                            text: "Atualizar"
                            enabled: !root.mouseSplit.running
                            surfaceColor: root.surface
                            hoverColor: root.surfaceRaised
                            borderColor: root.line
                            textColor: root.ink
                            onClicked: root.mouseSplit.refresh()
                        }
                        ActionButton {
                            objectName: "exportButton"
                            text: "Exportar CSV"
                            surfaceColor: root.surface
                            hoverColor: root.surfaceRaised
                            borderColor: root.line
                            textColor: root.ink
                            onClicked: root.mouseSplit.exportCsv()
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 90
                        radius: 15
                        color: root.surface
                        border.color: root.line
                        Column {
                            anchors.fill: parent
                            anchors.margins: 17
                            spacing: 8
                            Text {
                                text: "Desktop de entrada"
                                color: root.ink
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                            }
                            Text {
                                width: parent.width
                                text: root.mouseSplit.desktop
                                wrapMode: Text.Wrap
                                color: root.muted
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
                        color: root.surface
                        border.color: root.line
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
                                ScrollBar.vertical.policy: root.height < 700 ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded
                                ColumnLayout {
                                    width: Math.max(0, validationScroll.availableWidth - 15)
                                    spacing: 10
                                    Text {
                                        text: "Validação assistida"
                                        color: root.ink
                                        font.pixelSize: 15
                                        font.weight: Font.DemiBold
                                    }
                                    AppComboBox {
                                        objectName: "stepSelector"
                                        Layout.fillWidth: true
                                        model: root.mouseSplit.steps
                                        currentIndex: root.mouseSplit.stepIndex
                                        surfaceColor: root.surface
                                        hoverColor: root.surfaceRaised
                                        borderColor: root.line
                                        textColor: root.ink
                                        mutedColor: root.muted
                                        accentColor: root.accent
                                        onActivated: root.mouseSplit.selectStep(currentIndex)
                                        Accessible.name: "Etapa de teste"
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        Layout.minimumHeight: 42
                                        text: root.mouseSplit.stepInstructions
                                        wrapMode: Text.Wrap
                                        color: root.muted
                                        font.pixelSize: 12
                                        elide: Text.ElideRight
                                    }
                                    RowLayout {
                                        ActionButton {
                                            text: "Marcar início"
                                            surfaceColor: root.surface
                                            hoverColor: root.surfaceRaised
                                            borderColor: root.line
                                            textColor: root.ink
                                            onClicked: root.mouseSplit.beginStep()
                                        }
                                        Text {
                                            Layout.fillWidth: true
                                            text: root.mouseSplit.stepResult
                                            wrapMode: Text.Wrap
                                            color: root.muted
                                            font.pixelSize: 12
                                        }
                                    }
                                    Flow {
                                        Layout.fillWidth: true
                                        spacing: 6
                                        ActionButton {
                                            text: "Aprovado"
                                            surfaceColor: root.surface
                                            hoverColor: root.surfaceRaised
                                            borderColor: root.line
                                            textColor: root.green
                                            onClicked: root.mouseSplit.setVerdict("Aprovado")
                                        }
                                        ActionButton {
                                            text: "Reprovado"
                                            surfaceColor: root.surface
                                            hoverColor: root.surfaceRaised
                                            borderColor: root.line
                                            textColor: root.red
                                            onClicked: root.mouseSplit.setVerdict("Reprovado")
                                        }
                                        ActionButton {
                                            text: "Bloqueado"
                                            surfaceColor: root.surface
                                            hoverColor: root.surfaceRaised
                                            borderColor: root.line
                                            textColor: root.ink
                                            onClicked: root.mouseSplit.setVerdict("Bloqueado")
                                        }
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: root.mouseSplit.metrics
                                        color: root.muted
                                        font.pixelSize: 11
                                        wrapMode: Text.Wrap
                                    }
                                }
                            }
                            Rectangle { Layout.fillHeight: true; Layout.preferredWidth: 1; color: root.line }
                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.preferredWidth: 420
                                Layout.fillHeight: true
                                spacing: 9
                                Text {
                                    text: "Eventos recentes"
                                    color: root.ink
                                    font.pixelSize: 15
                                    font.weight: Font.DemiBold
                                }
                                Text {
                                    visible: root.mouseSplit.events.length === 0
                                    text: "Os eventos aparecem durante uma sessão."
                                    color: root.muted
                                    font.pixelSize: 12
                                }
                                ListView {
                                    id: diagnosticEvents
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    clip: true
                                    model: root.mouseSplit.events
                                    delegate: Text {
                                        id: eventLine
                                        required property string modelData
                                        width: diagnosticEvents.width
                                        text: eventLine.modelData
                                        color: root.muted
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
                            color: root.muted
                            font.pixelSize: 12
                            Layout.fillWidth: true
                        }
                        AppComboBox {
                            id: diagnosticMode
                            model: ["Prévia visual", "Supressão · 10 s", "Separar mouses · 60 s"]
                            enabled: !root.mouseSplit.running
                            Layout.preferredWidth: 180
                            surfaceColor: root.surface
                            hoverColor: root.surfaceRaised
                            borderColor: root.line
                            textColor: root.ink
                            mutedColor: root.muted
                            accentColor: root.accent
                            Accessible.name: "Modo de teste"
                        }
                        ActionButton {
                            text: root.mouseSplit.running ? "Parar e restaurar" : "Iniciar teste"
                            prominent: !root.mouseSplit.running
                            accentColor: root.accent
                            surfaceColor: root.surface
                            hoverColor: root.surfaceRaised
                            borderColor: root.line
                            textColor: root.ink
                            onClicked: {
                                if (root.mouseSplit.running) root.mouseSplit.stopSession()
                                else root.mouseSplit.startSession(diagnosticMode.currentIndex)
                            }
                        }
                    }
                }
            }
        }
    }

    Popup {
        id: inventoryPopup
        objectName: "inventoryPopup"
        x: (root.width - width) / 2
        y: (root.height - height) / 2
        width: Math.min(720, root.width - 48)
        height: Math.min(535, root.height - 48)
        modal: true
        focus: true
        padding: 22
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        background: Rectangle {
            radius: 16
            color: root.surface
            border.color: root.line
        }
        contentItem: ColumnLayout {
            spacing: 14
            RowLayout {
                Layout.fillWidth: true
                Text {
                    text: "Inventário técnico"
                    color: root.ink
                    font.pixelSize: 17
                    font.weight: Font.DemiBold
                }
                Item { Layout.fillWidth: true }
                ActionButton {
                    text: "Fechar"
                    quiet: true
                    surfaceColor: root.surface
                    hoverColor: root.surfaceRaised
                    borderColor: root.line
                    textColor: root.muted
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
                        color: root.ink
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                    }
                    Repeater {
                        model: root.mouseSplit.devices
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
                                text: inventoryMouse.name + "  ·  " + root.monitorNumber(inventoryMouse.monitorIndex) +
                                      "  ·  " + inventoryMouse.position
                                color: root.ink
                                font.pixelSize: 12
                            }
                            Text {
                                Layout.fillWidth: true
                                text: inventoryMouse.details + "  ·  Mov. " + inventoryMouse.movements +
                                      "  Bot. " + inventoryMouse.buttons + "  Roda " + inventoryMouse.wheels
                                color: root.muted
                                font.pixelSize: 11
                                wrapMode: Text.WrapAnywhere
                            }
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 1
                                color: root.line
                            }
                        }
                    }
                    Text {
                        Layout.topMargin: 8
                        text: "Monitores"
                        color: root.ink
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                    }
                    Repeater {
                        model: root.monitors
                        delegate: Text {
                            required property var modelData
                            Layout.fillWidth: true
                            text: "Tela " + (modelData.index + 1) + "  ·  " +
                                  modelData.resolution + "  ·  " +
                                  modelData.x + ", " + modelData.y +
                                  (modelData.scale ? "  ·  " + modelData.scale : "") +
                                  (modelData.primary ? "  ·  principal" : "")
                            color: root.muted
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }
        }
    }
}
