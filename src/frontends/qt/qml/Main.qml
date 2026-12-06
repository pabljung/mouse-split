pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import MouseSplit

ApplicationWindow {
    id: root
    objectName: "mouseSplitWindow"
    width: 1080
    height: 780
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
    property bool settingsShowName: false
    property string savedMouseDraft: ""
    readonly property bool mouseDraftDirty: root.settingsDeviceId.length > 0 &&
        (root.mouseDraft() !== root.savedMouseDraft || appearancePanel.dirty)
    readonly property color canvas: theme.canvas
    readonly property color surface: theme.surface
    readonly property color surfaceRaised: theme.raised
    readonly property color ink: theme.ink
    readonly property color muted: theme.secondaryInk
    readonly property color line: theme.stroke
    readonly property color accent: theme.primary
    readonly property color accentInk: theme.selectionInk
    readonly property color accentSoft: theme.selectionSurface
    readonly property color green: theme.success
    readonly property color red: theme.danger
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

    Design { id: theme; dark: root.mouseSplit.dark }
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

    function currentMouseId() {
        var device = root.mouseSplit.deviceAt(selectedSettingsMouse)
        return device ? device.deviceId : ""
    }

    function selectedMouseColor() {
        const device = root.mouseSplit.deviceAt(selectedSettingsMouse)
        return device && device.accent ? device.accent : root.accent
    }

    function selectedMouseName() {
        const device = root.mouseSplit.deviceAt(selectedSettingsMouse)
        return device && device.name ? device.name : "Mouse"
    }

    function mouseDraft() {
        return JSON.stringify([mouseName.text, mouseSensitivity.text, mouseSwap.checked, mouseColor.text,
            settingsShowName, mouseAccess.currentIndex, mouseSingleMonitor.currentIndex, settingsAllowedMonitors])
    }

    function loadMouseSettings() {
        var device = root.mouseSplit.deviceAt(selectedSettingsMouse)
        if (!device || !device.deviceId) {
            settingsDeviceId = ""
            mouseName.text = ""
            mouseSensitivity.text = "100"
            mouseSwap.checked = false
            mouseColor.text = ""
            settingsShowName = false
            mouseAccess.currentIndex = 1
            mouseSingleMonitor.currentIndex = 0
            settingsAllowedMonitors = []
            appearancePanel.load(null)
            savedMouseDraft = mouseDraft()
            return
        }
        settingsDeviceId = device.deviceId
        mouseName.text = device.customName || ""
        mouseSensitivity.text = String(device.sensitivity)
        mouseSwap.checked = device.swapButtons
        mouseColor.text = device.customColor || ""
        settingsShowName = device.showName
        mouseAccess.currentIndex = device.accessMode
        mouseSingleMonitor.currentIndex = Math.max(0, device.monitorIndex)
        settingsAllowedMonitors = device.allowedMonitorIndexes || []
        appearancePanel.load(device)
        savedMouseDraft = mouseDraft()
    }

    function saveSelectedMouse() {
        root.mouseSplit.saveDevice(root.currentMouseId(), mouseName.text,
                                   Number(mouseSensitivity.text), mouseSwap.checked,
                                   mouseColor.text, settingsShowName,
                                   mouseAccess.currentIndex, root.settingsAllowedMonitors,
                                   mouseSingleMonitor.currentIndex, appearancePanel.values)
    }

    function restoreSelectedAppearance() {
        const name = mouseName.text
        const sensitivity = mouseSensitivity.text
        const swapped = mouseSwap.checked
        const access = mouseAccess.currentIndex
        const single = mouseSingleMonitor.currentIndex
        const allowed = settingsAllowedMonitors
        if (mouseSplit.resetAppearance(currentMouseId())) {
            mouseName.text = name
            mouseSensitivity.text = sensitivity
            mouseSwap.checked = swapped
            mouseAccess.currentIndex = access
            mouseSingleMonitor.currentIndex = single
            settingsAllowedMonitors = allowed
        }
    }

    function scrollToAppearance() {
        Qt.callLater(function() {
            const flick = settingsScroll.contentItem as Flickable
            if (flick)
                flick.contentY = Math.max(0, appearancePanel.y - 45)
        })
    }

    function showAppearancePreview() {
        page = 1
        selectedSettingsMouse = 0
        loadMouseSettings()
        scrollToAppearance()
    }

    function openAppearanceForDevice(deviceId) {
        for (let i = 0; i < mouseSplit.deviceCount; ++i) {
            const device = mouseSplit.deviceAt(i)
            if (device && device.deviceId === deviceId) {
                selectedSettingsMouse = i
                break
            }
        }
        page = 1
        loadMouseSettings()
        scrollToAppearance()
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
        function onToast(kind, title, message) { toastHost.push(kind, title, message) }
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
                Layout.preferredWidth: 32
                Layout.preferredHeight: 32
                radius: 9
                color: "transparent"
                Image {
                    anchors.fill: parent
                    source: "qrc:/branding/app-icon.png"
                    fillMode: Image.PreserveAspectFit
                    smooth: true
                    mipmap: true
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
                    iconGlyph: ["mouse", "settings", "activity"][index]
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
                                    iconGlyph: "monitor"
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
                                    required property bool configured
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
                                            z: 2
                                            anchors.fill: parent
                                            anchors.leftMargin: 12
                                            anchors.rightMargin: 13
                                            spacing: 11
                                            AppIcon {
                                                glyph: "mouse"
                                                ink: deviceRow.accent
                                                Layout.preferredWidth: 24
                                                Layout.preferredHeight: 24
                                            }
                                            Text {
                                                text: deviceRow.name
                                                Layout.fillWidth: true
                                                color: root.ink
                                                font.pixelSize: 13
                                                font.weight: Font.Medium
                                                elide: Text.ElideRight
                                            }
                                            AppIcon {
                                                glyph: deviceRow.active ? "play" : "connected"
                                                ink: deviceRow.active ? root.green : root.muted
                                                Layout.preferredWidth: 15
                                                Layout.preferredHeight: 15
                                            }
                                            Text {
                                                text: deviceRow.active ? "Em uso" :
                                                      deviceRow.identified ? "Identificado" : "Conectado"
                                                color: deviceRow.active ? root.green : root.muted
                                                font.pixelSize: 11
                                            }
                                            Text {
                                                visible: deviceRow.configured && root.width >= 940
                                                text: "Configurado"
                                                color: root.accentInk
                                                font.pixelSize: 11
                                            }
                                            Text {
                                                text: deviceRow.accessSummary
                                                color: root.muted
                                                font.pixelSize: 12
                                                Layout.preferredWidth: 139
                                                horizontalAlignment: Text.AlignRight
                                            }
                                            ActionButton {
                                                text: "Personalizar"
                                                iconGlyph: "paint"
                                                quiet: true
                                                surfaceColor: root.surface
                                                hoverColor: root.surfaceRaised
                                                textColor: root.accentInk
                                                accentColor: root.accent
                                                onClicked: root.openAppearanceForDevice(deviceRow.deviceId)
                                                Accessible.name: "Personalizar " + deviceRow.name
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
                                visible: root.mouseSplit.deviceCount < 2
                                text: root.mouseSplit.deviceCount === 0 ?
                                      "Conecte um mouse e mova-o para identificá-lo." :
                                      "Conecte outro mouse para separar os ponteiros."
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
                            iconGlyph: "play"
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
                            iconGlyph: root.mouseSplit.running ? "pause" : "mouse"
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

            Item {
                ScrollView {
                    id: settingsScroll
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.bottom: mouseSaveBar.top
                    anchors.bottomMargin: 12
                    clip: true
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    ScrollBar.vertical: ScrollBar {
                        id: settingsScrollBar
                        policy: ScrollBar.AlwaysOn
                        visible: size < 1
                        contentItem: Rectangle {
                            implicitWidth: 5
                            radius: 3
                            color: settingsScrollBar.pressed ? root.accent : root.line
                        }
                    }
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
                            Layout.preferredHeight: mouseSettingsContent.implicitHeight + 44
                            radius: 16
                            color: root.surface
                            border.color: root.line
                            ColumnLayout {
                                id: mouseSettingsContent
                                anchors.fill: parent
                                anchors.margins: 22
                                spacing: 12
                                RowLayout {
                                    Layout.fillWidth: true
                                    Text {
                                        text: "Por mouse"
                                        color: root.ink
                                        font.pixelSize: 15
                                        font.weight: Font.DemiBold
                                    }
                                    Item { Layout.fillWidth: true }
                                    ActionButton {
                                        text: "Personalizar"
                                        iconGlyph: "paint"
                                        quiet: true
                                        surfaceColor: root.surface
                                        hoverColor: root.surfaceRaised
                                        textColor: root.accentInk
                                        accentColor: root.accent
                                        onClicked: root.scrollToAppearance()
                                    }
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
                                    Item { Layout.fillWidth: true }
                                }
                                Text {
                                    text: root.mouseSplit.running ? "Pare a sessão para alterar este mouse."
                                                                  : "Arrastar um mouse até uma tela define acesso só a ela. A sensibilidade vale apenas no MouseSplit."
                                    color: root.muted
                                    font.pixelSize: 11
                                }
                            }
                        }
                        AppearancePanel {
                            id: appearancePanel
                            objectName: "appearancePanel"
                            Layout.fillWidth: true
                            Layout.preferredHeight: implicitHeight
                            dark: root.mouseSplit.dark
                            surface: root.surface
                            raised: root.surfaceRaised
                            ink: root.ink
                            muted: root.muted
                            line: root.line
                            accent: root.accent
                            editable: !root.mouseSplit.running && root.mouseSplit.deviceCount > 0 && !root.mouseSplit.busy
                            cursorColor: /^#[0-9A-Fa-f]{6}$/.test(mouseColor.text) ? mouseColor.text : root.selectedMouseColor()
                            cursorName: mouseName.text.length ? mouseName.text : root.selectedMouseName()
                            showName: root.settingsShowName
                            onShowNameEdited: checked => root.settingsShowName = checked
                            onColorPicked: color => mouseColor.text = color
                            onPickCustomColor: mouseColor.text = root.mouseSplit.chooseColor(mouseColor.text)
                            onRestoreRequested: root.restoreSelectedAppearance()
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
                RowLayout {
                    id: mouseSaveBar
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    spacing: 12
                    Text {
                        Layout.fillWidth: true
                        text: root.mouseDraftDirty ? "Alterações não salvas" :
                              root.mouseSplit.running ? "Pare a sessão para editar." : "As opções salvas valem na próxima sessão."
                        color: root.mouseDraftDirty ? root.accentInk : root.muted
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }
                    ActionButton {
                        objectName: "saveMouseButton"
                        text: root.mouseSplit.busy && !root.mouseSplit.running ? "Salvando…" : "Salvar alterações"
                        iconGlyph: "save"
                        prominent: true
                        accentColor: root.accent
                        enabled: root.mouseDraftDirty && !root.mouseSplit.running &&
                                 mouseSensitivity.acceptableInput &&
                                 (mouseColor.text.length === 0 || /^#[0-9A-Fa-f]{6}$/.test(mouseColor.text)) &&
                                 (mouseAccess.currentIndex !== 2 || root.settingsAllowedMonitors.length > 0) &&
                                 appearancePanel.valid && !root.mouseSplit.busy
                        onClicked: root.saveSelectedMouse()
                    }
                }
            }

            DiagnosticsPage {
                mouseSplit: root.mouseSplit
                design: theme
                popupHost: root.contentItem
            }
        }
    }

    ToastHost {
        id: toastHost
        objectName: "toastHost"
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 18
        width: Math.min(330, root.width - 36)
        dark: root.mouseSplit.dark
        z: 100
    }
}
