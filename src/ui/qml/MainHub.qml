import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "components"

ApplicationWindow {
    id: root
    visible: true
    width: 1180
    height: 760
    minimumWidth: 820
    minimumHeight: 600
    title: qsTr("Screenshot")

    property int currentTab: 0
    readonly property bool hasUiPreferences: typeof UiPreferencesManager !== "undefined" && UiPreferencesManager !== null
    readonly property bool darkMode: hasUiPreferences && UiPreferencesManager.themeMode === "dark"
    readonly property bool sidebarCollapsed: hasUiPreferences && UiPreferencesManager.sidebarCollapsed
    readonly property bool hasRecorder: typeof screenRecorderEngine !== "undefined" && screenRecorderEngine !== null
    readonly property bool isRecordingNow: hasRecorder && screenRecorderEngine.isRecording
    readonly property bool isCapturingNow: typeof captureEngine !== "undefined" && captureEngine !== null && captureEngine.isCapturing
    readonly property var uiColors: RoPalette
    readonly property var paletteColors: RoPalette
    property string statusMessage: ""
    property bool statusIsError: false

    color: paletteColors.canvas
    font.pixelSize: 13
    Material.theme: darkMode ? Material.Dark : Material.Light
    Material.accent: paletteColors.accent
    Material.primary: paletteColors.accent

    Shortcut {
        sequence: "Shift+Print"
        context: Qt.ApplicationShortcut
        onActivated: captureEngine.requestRegionCapture(0)
    }
    Shortcut {
        sequence: "Print"
        context: Qt.ApplicationShortcut
        onActivated: captureEngine.requestFullscreenCapture(0)
    }
    Shortcut {
        sequence: "Alt+Print"
        context: Qt.ApplicationShortcut
        onActivated: captureEngine.requestWindowCapture(0)
    }
    Shortcut {
        sequence: "Ctrl+Print"
        context: Qt.ApplicationShortcut
        onActivated: captureEngine.requestRegionCapture(5)
    }
    Shortcut {
        sequence: "Ctrl+Shift+R"
        context: Qt.ApplicationShortcut
        enabled: captureEngine.hasLastRegion
        onActivated: captureEngine.requestLastRegionCapture(0)
    }
    Shortcut {
        sequence: "Ctrl+Shift+L"
        context: Qt.ApplicationShortcut
        onActivated: root.currentTab = 1
    }
    Shortcut {
        sequence: "Ctrl+,"
        context: Qt.ApplicationShortcut
        onActivated: root.currentTab = 2
    }

    function showStatus(message, isError) {
        statusMessage = message;
        statusIsError = isError;
        statusTimer.restart();
    }

    function toggleScreenRecording() {
        if (!root.hasRecorder) {
            root.showStatus(qsTr("Screen recorder is unavailable."), true);
            return;
        }
        if (screenRecorderEngine.isRecording) {
            screenRecorderEngine.stopRecording();
            return;
        }
        var dir = (typeof settingsManager !== "undefined" && settingsManager && settingsManager.saveDirectory)
                  ? settingsManager.saveDirectory : "/tmp";
        var stamp = Qt.formatDateTime(new Date(), "yyyyMMdd_HHmmss");
        var outPath = dir + "/recording_" + stamp + ".mp4";
        var started = screenRecorderEngine.startRecordingWithOptions({
            outputPath: outPath,
            framerate: 30,
            recordMic: screenRecorderEngine.micEnabled,
            recordSystemAudio: screenRecorderEngine.systemAudioEnabled,
            cameraOverlay: false,
            produceGif: false,
            gifFramerate: 15
        });
        if (started) {
            root.showStatus(qsTr("Screen recording started."), false);
        }
    }

    Connections {
        target: captureEngine
        function onCaptureSuccess(filePath, fileName, savedToDisk, copiedToClipboard) {
            var destinations = [];
            if (savedToDisk)
                destinations.push(qsTr("Saved to library"));
            if (copiedToClipboard)
                destinations.push(qsTr("Copied"));
            root.showStatus(destinations.length ? destinations.join(" · ") : qsTr("Capture ready"), false);
        }
        function onCaptureError(message) {
            root.showStatus(message, true);
        }
        function onColorCopied(hexColor) {
            root.showStatus(qsTr("Color %1 copied").arg(hexColor), false);
        }
    }
    Connections {
        target: root.hasRecorder ? screenRecorderEngine : null
        function onRecordingFinished(outputPath, isGif) {
            root.showStatus(qsTr("Recording saved: %1").arg(outputPath), false);
        }
        function onRecordingFailed(errorMessage) {
            root.showStatus(errorMessage, true);
        }
    }
    Timer {
        id: statusTimer
        interval: 4200
        onTriggered: root.statusMessage = ""
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 10

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 54
            radius: RoTokens.radiusMd
            color: paletteColors.shell
            border.color: paletteColors.border
            border.width: 1
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 12
                spacing: 12
                Image {
                    source: "qrc:/qt/qml/ro_screenshot/assets/logo.svg"
                    sourceSize.width: 24
                    sourceSize.height: 24
                    Layout.preferredWidth: 24
                    Layout.preferredHeight: 24
                }
                Text {
                    text: qsTr("Screenshot")
                    color: paletteColors.text
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                }
                Text {
                    text: qsTr("Capture workspace")
                    color: paletteColors.textSoft
                    font.pixelSize: 12
                    Layout.fillWidth: true
                }
                Rectangle {
                    id: statusPill
                    Layout.preferredHeight: 28
                    Layout.preferredWidth: statusPillRow.implicitWidth + 20
                    radius: 14
                    color: root.isRecordingNow
                           ? RoPalette.alpha(paletteColors.danger, 0.14)
                           : (root.isCapturingNow ? RoPalette.alpha(paletteColors.warning, 0.14) : paletteColors.card)
                    border.color: root.isRecordingNow
                                  ? paletteColors.danger
                                  : (root.isCapturingNow ? paletteColors.warning : paletteColors.border)
                    border.width: 1
                    Accessible.role: Accessible.StatusBar
                    Accessible.name: statusPillText.text

                    RowLayout {
                        id: statusPillRow
                        anchors.centerIn: parent
                        spacing: 7
                        Rectangle {
                            Layout.preferredWidth: 8
                            Layout.preferredHeight: 8
                            radius: 4
                            color: root.isRecordingNow
                                   ? paletteColors.danger
                                   : (root.isCapturingNow ? paletteColors.warning : paletteColors.success)
                        }
                        Text {
                            id: statusPillText
                            text: {
                                if (root.isRecordingNow) {
                                    return screenRecorderEngine.isPaused
                                           ? qsTr("Paused · %1").arg(screenRecorderEngine.formattedDuration)
                                           : qsTr("Recording · %1").arg(screenRecorderEngine.formattedDuration);
                                }
                                if (root.isCapturingNow)
                                    return qsTr("Capturing...");
                                return qsTr("Ready");
                            }
                            color: root.isRecordingNow
                                   ? (RoPalette.darkMode ? paletteColors.danger : Qt.darker(paletteColors.danger, 1.2))
                                   : (root.isCapturingNow ? paletteColors.text : paletteColors.textMuted)
                            font.pixelSize: 12
                            font.weight: (root.isRecordingNow || root.isCapturingNow) ? Font.DemiBold : Font.Normal
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 12
            Rectangle {
                Layout.preferredWidth: root.sidebarCollapsed ? 64 : 176
                Layout.fillHeight: true
                radius: RoTokens.radiusLg
                color: paletteColors.sidebar
                border.color: paletteColors.border
                border.width: 1
                Behavior on Layout.preferredWidth {
                    NumberAnimation {
                        duration: RoTokens.motionFastMs * RoMotionScale.factor
                        easing.type: Easing.OutCubic
                    }
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 4
                        spacing: 4
                        Text {
                            visible: !root.sidebarCollapsed
                            text: qsTr("WORKSPACE")
                            color: paletteColors.textMuted
                            font.pixelSize: 10
                            font.weight: Font.DemiBold
                            font.letterSpacing: 1.1
                            Layout.leftMargin: 8
                            Layout.fillWidth: true
                        }
                        Item {
                            visible: root.sidebarCollapsed
                            Layout.fillWidth: true
                        }
                        Button {
                            id: sidebarToggleBtn
                            visible: root.hasUiPreferences
                            flat: true
                            hoverEnabled: true
                            focusPolicy: Qt.StrongFocus
                            Layout.preferredWidth: 28
                            Layout.preferredHeight: 28
                            Layout.alignment: root.sidebarCollapsed ? Qt.AlignHCenter : Qt.AlignVCenter
                            Accessible.name: root.sidebarCollapsed ? qsTr("Expand sidebar") : qsTr("Collapse sidebar")
                            ToolTip.visible: hovered
                            ToolTip.text: Accessible.name
                            ToolTip.delay: 350
                            onClicked: UiPreferencesManager.toggleSidebar()
                            contentItem: Text {
                                text: root.sidebarCollapsed ? "»" : "«"
                                color: paletteColors.textMuted
                                font.pixelSize: 14
                                font.bold: true
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                radius: RoTokens.radiusSm
                                color: sidebarToggleBtn.hovered ? paletteColors.cardHover : "transparent"
                                border.color: sidebarToggleBtn.activeFocus ? paletteColors.accent : "transparent"
                                border.width: sidebarToggleBtn.activeFocus ? RoTokens.focusRingWidth : 0
                            }
                        }
                    }

                    RoNavItem {
                        Layout.fillWidth: true
                        label: qsTr("Capture")
                        iconSource: "qrc:/qt/qml/ro_screenshot/assets/icon-capture.svg"
                        active: root.currentTab === 0
                        compact: root.sidebarCollapsed
                        colors: paletteColors
                        onClicked: root.currentTab = 0
                    }
                    RoNavItem {
                        Layout.fillWidth: true
                        label: qsTr("Library")
                        iconSource: "qrc:/qt/qml/ro_screenshot/assets/icon-gallery.svg"
                        badge: libraryManager.count > 0 ? String(libraryManager.count) : ""
                        active: root.currentTab === 1
                        compact: root.sidebarCollapsed
                        colors: paletteColors
                        onClicked: root.currentTab = 1
                    }
                    RoNavItem {
                        Layout.fillWidth: true
                        label: qsTr("Settings")
                        iconSource: "qrc:/qt/qml/ro_screenshot/assets/icon-settings.svg"
                        active: root.currentTab === 2
                        compact: root.sidebarCollapsed
                        colors: paletteColors
                        onClicked: root.currentTab = 2
                    }
                    Item {
                        Layout.fillHeight: true
                    }
                    Rectangle {
                        visible: !root.sidebarCollapsed
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        color: paletteColors.border
                    }
                    Text {
                        visible: !root.sidebarCollapsed
                        text: qsTr("QUICK KEYS")
                        color: paletteColors.textMuted
                        font.pixelSize: 10
                        font.weight: Font.DemiBold
                        font.letterSpacing: 1.1
                        Layout.leftMargin: 8
                        Layout.topMargin: 8
                    }
                    KeyHint {
                        visible: !root.sidebarCollapsed
                        title: qsTr("Region")
                        key: "Shift+PrtSc"
                        colors: paletteColors
                    }
                    KeyHint {
                        visible: !root.sidebarCollapsed
                        title: qsTr("Screen")
                        key: "PrtSc"
                        colors: paletteColors
                    }
                    KeyHint {
                        visible: !root.sidebarCollapsed
                        title: qsTr("Window")
                        key: "Alt+PrtSc"
                        colors: paletteColors
                    }
                    Item {
                        Layout.preferredHeight: 4
                    }
                }
            }

            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: root.currentTab
                Item {
                    ScrollView {
                        anchors.fill: parent
                        clip: true
                        contentWidth: availableWidth
                        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                        ColumnLayout {
                            width: parent ? Math.min(parent.width, 1000) : 1000
                            anchors.horizontalCenter: parent ? parent.horizontalCenter : undefined
                            spacing: 14
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.minimumHeight: 252
                                Layout.preferredHeight: Math.max(252, heroRow.implicitHeight + 56)
                                radius: RoTokens.radiusLg
                                color: paletteColors.card
                                border.color: paletteColors.border
                                border.width: 1
                                clip: true
                                Rectangle {
                                    width: parent.width * 0.46
                                    height: parent.height * 1.45
                                    x: parent.width * 0.65
                                    y: -parent.height * 0.2
                                    radius: width / 2
                                    rotation: -18
                                    color: paletteColors.accentSoft
                                    opacity: 0.9
                                }
                                RowLayout {
                                    id: heroRow
                                    anchors.fill: parent
                                    anchors.margins: 28
                                    spacing: 24
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 8
                                        Text {
                                            text: qsTr("CAPTURE STUDIO")
                                            color: paletteColors.accent
                                            font.pixelSize: 11
                                            font.weight: Font.DemiBold
                                            font.letterSpacing: 1.5
                                        }
                                        Text {
                                            text: qsTr("Frame exactly what matters.")
                                            color: paletteColors.text
                                            font.pixelSize: 29
                                            font.weight: Font.DemiBold
                                            wrapMode: Text.WordWrap
                                            Layout.maximumWidth: 440
                                        }
                                        Text {
                                            text: qsTr("Select a region, grab a display, or save a focused window. Your workflow stays one keystroke away.")
                                            color: paletteColors.textMuted
                                            font.pixelSize: 13
                                            wrapMode: Text.WordWrap
                                            Layout.maximumWidth: 470
                                        }
                                        Item {
                                            Layout.preferredHeight: 4
                                        }
                                        RoButton {
                                            text: qsTr("New region capture")
                                            variant: "primary"
                                            colors: paletteColors
                                            implicitWidth: 188
                                            implicitHeight: 40
                                            onClicked: captureEngine.requestRegionCapture(0)
                                        }
                                    }
                                    Item {
                                        Layout.preferredWidth: 188
                                        Layout.preferredHeight: 188
                                        Rectangle {
                                            anchors.centerIn: parent
                                            width: 164
                                            height: 164
                                            radius: 82
                                            color: paletteColors.accent
                                            opacity: 0.12
                                        }
                                        Rectangle {
                                            anchors.centerIn: parent
                                            width: 126
                                            height: 126
                                            radius: 63
                                            color: paletteColors.card
                                            border.color: paletteColors.accent
                                            border.width: 2
                                        }
                                        Rectangle {
                                            anchors.centerIn: parent
                                            width: 52
                                            height: 52
                                            radius: 26
                                            color: paletteColors.accent
                                        }
                                        Rectangle {
                                            anchors.centerIn: parent
                                            width: 12
                                            height: 12
                                            radius: RoTokens.radiusXs
                                            color: RoPalette.selectionText
                                        }
                                    }
                                }
                            }
                            Text {
                                text: qsTr("Choose a capture mode")
                                color: paletteColors.text
                                font.pixelSize: 16
                                font.weight: Font.DemiBold
                                Layout.topMargin: 4
                            }
                            GridLayout {
                                id: modeGrid
                                Layout.fillWidth: true
                                columns: width > 660 ? 2 : 1
                                columnSpacing: 12
                                rowSpacing: 12
                                ModeCard {
                                    title: qsTr("Region")
                                    detail: qsTr("Draw a precise selection with the loupe.")
                                    keyText: "Shift+PrtSc"
                                    glyphSource: "qrc:/qt/qml/ro_screenshot/assets/icon-crosshair.svg"
                                    colors: paletteColors
                                    onClicked: captureEngine.requestRegionCapture(0)
                                }
                                ModeCard {
                                    title: qsTr("Entire display")
                                    detail: qsTr("Capture every connected display at once.")
                                    keyText: "PrtSc"
                                    glyphSource: "qrc:/qt/qml/ro_screenshot/assets/icon-fullscreen.svg"
                                    colors: paletteColors
                                    onClicked: captureEngine.requestFullscreenCapture(0)
                                }
                                ModeCard {
                                    title: qsTr("Active window")
                                    detail: qsTr("Keep the current window in focus.")
                                    keyText: "Alt+PrtSc"
                                    glyphSource: "qrc:/qt/qml/ro_screenshot/assets/icon-window.svg"
                                    colors: paletteColors
                                    onClicked: captureEngine.requestWindowCapture(0)
                                }
                                ModeCard {
                                    title: qsTr("Timed region")
                                    detail: qsTr("A five-second pause for menus and popovers.")
                                    keyText: "Ctrl+PrtSc"
                                    glyphSource: "qrc:/qt/qml/ro_screenshot/assets/icon-timer.svg"
                                    colors: paletteColors
                                    onClicked: captureEngine.requestRegionCapture(5)
                                }
                                ModeCard {
                                    Layout.columnSpan: modeGrid.columns > 1 ? 2 : 1
                                    title: root.isRecordingNow ? qsTr("Stop screen recording") : qsTr("Screen Recording")
                                    detail: root.isRecordingNow
                                            ? qsTr("Recording active (%1). Click to stop and save.").arg(screenRecorderEngine.formattedDuration)
                                            : qsTr("Record your display to video with floating HUD controls.")
                                    keyText: root.isRecordingNow ? qsTr("Active") : qsTr("Video")
                                    glyphSource: "qrc:/qt/qml/ro_screenshot/assets/icon-capture.svg"
                                    activeState: root.isRecordingNow
                                    colors: paletteColors
                                    onClicked: root.toggleScreenRecording()
                                }
                            }
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 52
                                radius: RoTokens.radiusMd
                                color: paletteColors.shell
                                border.color: paletteColors.border
                                border.width: 1
                                visible: captureEngine.hasLastRegion
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 15
                                    anchors.rightMargin: 10
                                    Text {
                                        text: qsTr("Repeat the last region")
                                        color: paletteColors.text
                                        font.pixelSize: 13
                                        font.weight: Font.DemiBold
                                        Layout.fillWidth: true
                                    }
                                    Text {
                                        text: "Ctrl+Shift+R"
                                        color: paletteColors.textSoft
                                        font.family: "monospace"
                                        font.pixelSize: 11
                                    }
                                    RoButton {
                                        text: qsTr("Repeat")
                                        colors: paletteColors
                                        implicitWidth: 82
                                        onClicked: captureEngine.requestLastRegionCapture(0)
                                    }
                                }
                            }
                            Item {
                                Layout.preferredHeight: 8
                            }
                        }
                    }
                }
                LibraryView {
                    colors: paletteColors
                }
                SettingsView {
                    colors: paletteColors
                }
            }
        }
    }

    Rectangle {
        parent: Overlay.overlay
        width: parent ? Math.min(440, parent.width - 40) : 440
        height: toastRow.implicitHeight + 24
        anchors.horizontalCenter: parent ? parent.horizontalCenter : undefined
        anchors.bottom: parent ? parent.bottom : undefined
        anchors.bottomMargin: 26
        radius: RoTokens.radiusMd
        color: paletteColors.cardStrong
        border.color: root.statusIsError ? paletteColors.danger : paletteColors.success
        border.width: 1
        opacity: root.statusMessage.length > 0 ? 1 : 0
        visible: opacity > 0
        z: 1000
        Behavior on opacity {
            NumberAnimation {
                duration: RoTokens.motionFastMs * RoMotionScale.factor
            }
        }
        RowLayout {
            id: toastRow
            anchors.fill: parent
            anchors.margins: 12
            spacing: 10
            Rectangle {
                Layout.preferredWidth: 8
                Layout.preferredHeight: 8
                radius: 4
                color: root.statusIsError ? paletteColors.danger : paletteColors.success
            }
            Text {
                text: root.statusMessage
                color: paletteColors.text
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
        }
    }

    component KeyHint: RowLayout {
        id: keyHint
        property string title: ""
        property string key: ""
        property var colors: RoPalette
        Layout.fillWidth: true
        Layout.leftMargin: 8
        Layout.rightMargin: 8
        Text {
            text: keyHint.title
            color: keyHint.colors.textSoft
            font.pixelSize: 11
            Layout.fillWidth: true
        }
        Text {
            text: keyHint.key
            color: keyHint.colors.textMuted
            font.pixelSize: 10
            font.family: "monospace"
        }
    }
    component ModeCard: Button {
        id: modeButton
        property string title: ""
        property string detail: ""
        property string keyText: ""
        property string glyphSource: ""
        property bool activeState: false
        property var colors: RoPalette
        Layout.fillWidth: true
        Layout.preferredHeight: 106
        padding: 15
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus
        Accessible.name: title
        Accessible.description: detail
        contentItem: RowLayout {
            spacing: 13
            Rectangle {
                Layout.preferredWidth: 42
                Layout.preferredHeight: 42
                radius: RoTokens.radiusMd
                color: modeButton.activeState
                       ? RoPalette.alpha(modeButton.colors.danger, 0.16)
                       : modeButton.colors.accentSoft
                RoIcon {
                    anchors.centerIn: parent
                    iconSource: modeButton.glyphSource
                    color: modeButton.activeState ? modeButton.colors.danger : modeButton.colors.accent
                    sourceSize.width: 21
                    sourceSize.height: 21
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 3
                Text {
                    text: modeButton.title
                    color: modeButton.colors.text
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }
                Text {
                    text: modeButton.detail
                    color: modeButton.colors.textMuted
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
            }
            Text {
                text: modeButton.keyText
                color: modeButton.activeState ? modeButton.colors.danger : modeButton.colors.textSoft
                font.family: "monospace"
                font.pixelSize: 10
                font.bold: modeButton.activeState
                Layout.alignment: Qt.AlignTop
            }
        }
        background: Rectangle {
            radius: RoTokens.radiusMd
            color: modeButton.hovered ? modeButton.colors.cardHover : modeButton.colors.card
            border.color: modeButton.activeFocus
                          ? modeButton.colors.accent
                          : (modeButton.activeState ? modeButton.colors.danger : (modeButton.hovered ? modeButton.colors.accentMuted : modeButton.colors.border))
            border.width: modeButton.activeFocus ? RoTokens.focusRingWidth : 1
        }
    }
}
