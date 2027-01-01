import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import "components"

Item {
    id: root
    property var colors: RoPalette
    property bool isSaveDirValid: settingsManager.saveDirectory.length > 0
    readonly property bool hasAutostartManager: typeof autostartManager !== "undefined" && autostartManager !== null
    property bool autostartChecked: {
        if (!hasAutostartManager)
            return false
        if (typeof autostartManager.autostartEnabled !== "undefined")
            return Boolean(autostartManager.autostartEnabled)
        if (typeof autostartManager.enabled !== "undefined")
            return Boolean(autostartManager.enabled)
        if (typeof autostartManager.isAutostartEnabled === "function")
            return Boolean(autostartManager.isAutostartEnabled())
        return false
    }

    FolderDialog {
        id: folderDialog
        title: qsTr("Choose save folder")
        currentFolder: settingsManager.saveDirectory.length > 0
                       ? ("file://" + encodeURI(settingsManager.saveDirectory).replace(/#/g, "%23").replace(/\?/g, "%3F"))
                       : ""
        onAccepted: {
            var path = decodeURIComponent(selectedFolder.toString())
            if (path.startsWith("file://")) path = path.substring(7)
            if (path.length > 0 && path !== settingsManager.saveDirectory) {
                settingsManager.saveDirectory = path
                snackbar.showMessage(qsTr("Save folder updated."), "success")
            }
        }
    }

    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        clip: true
        ColumnLayout {
            id: settingsColumn
            width: parent ? Math.min(parent.width - 48, 720) : 720
            anchors.horizontalCenter: parent ? parent.horizontalCenter : undefined
            spacing: 14
            Item { Layout.preferredHeight: 12 }

            RowLayout {
                Layout.fillWidth: true
                Text { text: qsTr("Settings"); color: colors.text; font.pixelSize: 20; font.bold: true; Layout.fillWidth: true }
            }

            RoSection {
                Layout.fillWidth: true
                title: qsTr("Storage")
                iconSource: "qrc:/qt/qml/ro_screenshot/assets/icon-folder.svg"
                colors: root.colors

                RowLayout {
                    Layout.fillWidth: true; spacing: 8
                    TextField {
                        id: saveDirField
                        Layout.fillWidth: true
                        text: settingsManager.saveDirectory
                        color: colors.text; placeholderTextColor: colors.textMuted; font.pixelSize: 13
                        Accessible.name: qsTr("Save directory path")
                        background: Rectangle {
                            implicitHeight: 36; color: colors.codeBg
                            border.color: saveDirField.activeFocus ? colors.accent : colors.border
                            border.width: saveDirField.activeFocus ? RoTokens.focusRingWidth : 1
                            radius: RoTokens.radiusSm
                        }
                        onEditingFinished: {
                            var trimmed = text.trim()
                            if (trimmed.length === 0) {
                                text = settingsManager.saveDirectory
                                return
                            }
                            if (trimmed !== settingsManager.saveDirectory) {
                                settingsManager.saveDirectory = trimmed
                                snackbar.showMessage(qsTr("Save folder updated."), "success")
                            }
                        }
                    }
                    RoButton {
                        text: qsTr("Browse"); variant: "primary"; colors: root.colors; implicitWidth: 92
                        Accessible.name: qsTr("Browse save folder")
                        onClicked: folderDialog.open()
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Text { text: qsTr("Group by month subfolders"); color: colors.textMuted; font.pixelSize: 13; Layout.fillWidth: true }
                    Switch {
                        checked: settingsManager.createSubfoldersByMonth
                        Accessible.name: qsTr("Group by month subfolders")
                        onToggled: settingsManager.createSubfoldersByMonth = checked
                    }
                }
            }

            RoSection {
                Layout.fillWidth: true
                title: qsTr("File naming & format")
                iconSource: "qrc:/qt/qml/ro_screenshot/assets/icon-tags.svg"
                colors: root.colors

                TextField {
                    id: fileNameTemplateField
                    Layout.fillWidth: true
                    text: settingsManager.fileNameTemplate
                    color: colors.text; placeholderTextColor: colors.textMuted; font.pixelSize: 13; font.family: "monospace"
                    Accessible.name: qsTr("File name template")
                    background: Rectangle {
                        implicitHeight: 36; color: colors.codeBg
                        border.color: fileNameTemplateField.activeFocus ? colors.accent : colors.border
                        border.width: fileNameTemplateField.activeFocus ? RoTokens.focusRingWidth : 1
                        radius: RoTokens.radiusSm
                    }
                    onEditingFinished: settingsManager.fileNameTemplate = text
                }
                Text { text: qsTr("Preview: %1").arg(settingsManager.previewFileName); color: colors.textMuted; font.pixelSize: 11; font.family: "monospace" }
                RowLayout {
                    Layout.fillWidth: true; spacing: 6
                    Text { text: qsTr("Format"); color: colors.textMuted; font.pixelSize: 12; Layout.preferredWidth: 60 }
                    Repeater {
                        model: ["png", "jpg", "webp"]
                        delegate: Button {
                            id: formatBtn
                            required property string modelData
                            text: formatBtn.modelData.toUpperCase()
                            checkable: true; checked: settingsManager.imageFormat === formatBtn.modelData
                            hoverEnabled: true
                            focusPolicy: Qt.StrongFocus
                            Accessible.name: qsTr("Image format %1").arg(formatBtn.modelData.toUpperCase())
                            onClicked: settingsManager.imageFormat = formatBtn.modelData
                            contentItem: Text { text: formatBtn.text; color: formatBtn.checked ? RoPalette.selectionText : colors.textSoft; font.pixelSize: 11; font.bold: formatBtn.checked; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                            background: Rectangle {
                                implicitWidth: 64; implicitHeight: 30
                                color: formatBtn.checked ? colors.accent : (formatBtn.hovered ? colors.cardHover : colors.codeBg)
                                border.color: formatBtn.activeFocus ? (formatBtn.checked ? colors.text : colors.accent) : (formatBtn.checked ? "transparent" : colors.border)
                                border.width: formatBtn.activeFocus ? RoTokens.focusRingWidth : 1
                                radius: 7
                            }
                        }
                    }
                    Item { Layout.fillWidth: true }
                    Text {
                        visible: settingsManager.imageFormat === "jpg" || settingsManager.imageFormat === "webp"
                        text: qsTr("Quality %1%").arg(settingsManager.jpegQuality)
                        color: colors.textSoft; font.pixelSize: 12
                    }
                    Slider {
                        visible: settingsManager.imageFormat === "jpg" || settingsManager.imageFormat === "webp"
                        Layout.preferredWidth: 140; from: 10; to: 100; stepSize: 5
                        value: settingsManager.jpegQuality
                        Accessible.name: qsTr("Image compression quality")
                        onMoved: settingsManager.jpegQuality = value
                    }
                }
            }

            RoSection {
                Layout.fillWidth: true
                title: qsTr("After capture")
                iconSource: "qrc:/qt/qml/ro_screenshot/assets/icon-bolt.svg"
                colors: root.colors

                InlineStatus {
                    visible: !settingsManager.autoCopyToClipboard && !settingsManager.autoSaveToDisk
                    status: "warning"
                    text: qsTr("Both copy and save are off — captures will be lost.")
                    colors: root.colors
                }
                RowLayout {
                    Layout.fillWidth: true
                    Text { text: qsTr("Copy to clipboard"); color: colors.textMuted; font.pixelSize: 13; Layout.fillWidth: true }
                    Switch {
                        checked: settingsManager.autoCopyToClipboard
                        Accessible.name: qsTr("Copy to clipboard after capture")
                        onToggled: settingsManager.autoCopyToClipboard = checked
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Text { text: qsTr("Save to disk"); color: colors.textMuted; font.pixelSize: 13; Layout.fillWidth: true }
                    Switch {
                        checked: settingsManager.autoSaveToDisk
                        Accessible.name: qsTr("Save to disk after capture")
                        onToggled: settingsManager.autoSaveToDisk = checked
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Text { text: qsTr("Desktop notification"); color: colors.textMuted; font.pixelSize: 13; Layout.fillWidth: true }
                    Switch {
                        checked: settingsManager.showNotification
                        Accessible.name: qsTr("Show desktop notification after capture")
                        onToggled: settingsManager.showNotification = checked
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Text { text: qsTr("Play shutter sound"); color: colors.textMuted; font.pixelSize: 13; Layout.fillWidth: true }
                    Switch {
                        checked: settingsManager.playShutterSound
                        Accessible.name: qsTr("Play shutter sound on capture")
                        onToggled: settingsManager.playShutterSound = checked
                    }
                }
            }

            RoSection {
                Layout.fillWidth: true
                title: qsTr("Selection & loupe")
                iconSource: "qrc:/qt/qml/ro_screenshot/assets/icon-crosshair.svg"
                colors: root.colors

                RowLayout {
                    Layout.fillWidth: true
                    Text { text: qsTr("Magnifier loupe with color picker"); color: colors.textMuted; font.pixelSize: 13; Layout.fillWidth: true }
                    Switch {
                        checked: settingsManager.magnifierEnabled
                        Accessible.name: qsTr("Enable magnifier loupe with color picker")
                        onToggled: settingsManager.magnifierEnabled = checked
                    }
                }
                RowLayout {
                    visible: settingsManager.magnifierEnabled
                    Layout.fillWidth: true; spacing: 10
                    Text { text: qsTr("Zoom %1x").arg(settingsManager.magnifierZoom); color: colors.textSoft; font.pixelSize: 12; Layout.preferredWidth: 70 }
                    Slider {
                        Layout.fillWidth: true; from: 2; to: 16; stepSize: 2
                        value: settingsManager.magnifierZoom
                        Accessible.name: qsTr("Magnifier zoom level")
                        onMoved: settingsManager.magnifierZoom = value
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Text { text: qsTr("Close overlay after capture"); color: colors.textMuted; font.pixelSize: 13; Layout.fillWidth: true }
                    Switch {
                        checked: settingsManager.closeOverlayOnCapture
                        Accessible.name: qsTr("Close selection overlay after capture")
                        onToggled: settingsManager.closeOverlayOnCapture = checked
                    }
                }
            }

            RoSection {
                visible: typeof languageManager !== "undefined" && languageManager !== null
                Layout.fillWidth: true
                title: qsTr("Language")
                iconSource: "qrc:/qt/qml/ro_screenshot/assets/icon-language.svg"
                colors: root.colors

                Flow {
                    Layout.fillWidth: true
                    spacing: 6
                    Button {
                        id: systemLangBtn
                        text: qsTr("System default")
                        checkable: true
                        checked: typeof languageManager !== "undefined" && languageManager !== null && languageManager.followSystemLanguage
                        hoverEnabled: true
                        focusPolicy: Qt.StrongFocus
                        Accessible.name: qsTr("Follow system language")
                        onClicked: {
                            languageManager.resetToSystemLanguage()
                            snackbar.showMessage(qsTr("Language set to system default (%1).").arg(languageManager.currentLanguageLabel), "success")
                        }
                        contentItem: Text {
                            text: systemLangBtn.text
                            color: systemLangBtn.checked ? RoPalette.selectionText : colors.textSoft
                            font.pixelSize: 11
                            font.bold: systemLangBtn.checked
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        background: Rectangle {
                            implicitWidth: Math.max(108, systemLangBtn.contentItem.implicitWidth + 24)
                            implicitHeight: 30
                            color: systemLangBtn.checked ? colors.accent : (systemLangBtn.hovered ? colors.cardHover : colors.codeBg)
                            border.color: systemLangBtn.activeFocus ? (systemLangBtn.checked ? colors.text : colors.accent) : (systemLangBtn.checked ? "transparent" : colors.border)
                            border.width: systemLangBtn.activeFocus ? RoTokens.focusRingWidth : 1
                            radius: 7
                        }
                    }
                    Repeater {
                        model: (typeof languageManager !== "undefined" && languageManager !== null) ? languageManager.supportedLanguages : []
                        delegate: Button {
                            id: langBtn
                            required property var modelData
                            text: langBtn.modelData.nativeLabel
                            checkable: true
                            checked: typeof languageManager !== "undefined" && languageManager !== null && !languageManager.followSystemLanguage && languageManager.currentLanguage === langBtn.modelData.code
                            hoverEnabled: true
                            focusPolicy: Qt.StrongFocus
                            Accessible.name: qsTr("Switch interface language to %1").arg(langBtn.modelData.nativeLabel)
                            onClicked: {
                                if (languageManager.setLanguage(langBtn.modelData.code)) {
                                    snackbar.showMessage(qsTr("Language changed to %1.").arg(langBtn.modelData.nativeLabel), "success")
                                }
                            }
                            contentItem: Text {
                                text: langBtn.text
                                color: langBtn.checked ? RoPalette.selectionText : colors.textSoft
                                font.pixelSize: 11
                                font.bold: langBtn.checked
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                implicitWidth: Math.max(76, langBtn.contentItem.implicitWidth + 20)
                                implicitHeight: 30
                                color: langBtn.checked ? colors.accent : (langBtn.hovered ? colors.cardHover : colors.codeBg)
                                border.color: langBtn.activeFocus ? (langBtn.checked ? colors.text : colors.accent) : (langBtn.checked ? "transparent" : colors.border)
                                border.width: langBtn.activeFocus ? RoTokens.focusRingWidth : 1
                                radius: 7
                            }
                        }
                    }
                }
                Text {
                    text: qsTr("Active language: %1").arg((typeof languageManager !== "undefined" && languageManager !== null) ? languageManager.currentLanguageLabel : "")
                    color: colors.textMuted
                    font.pixelSize: 11
                }
            }

            RoSection {
                visible: root.hasAutostartManager
                Layout.fillWidth: true
                title: qsTr("System")
                iconSource: "qrc:/qt/qml/ro_screenshot/assets/icon-settings.svg"
                colors: root.colors

                RowLayout {
                    Layout.fillWidth: true
                    Text { text: qsTr("Start automatically at login"); color: colors.textMuted; font.pixelSize: 13; Layout.fillWidth: true }
                    Switch {
                        id: autostartSwitch
                        checked: root.autostartChecked
                        Accessible.name: qsTr("Start automatically at login")
                        onToggled: {
                            if (!root.hasAutostartManager)
                                return
                            var ok = false
                            if (typeof autostartManager.setAutostartEnabled === "function") {
                                ok = autostartManager.setAutostartEnabled(checked)
                            } else if (typeof autostartManager.autostartEnabled !== "undefined") {
                                autostartManager.autostartEnabled = checked
                                ok = true
                            } else if (typeof autostartManager.enabled !== "undefined") {
                                autostartManager.enabled = checked
                                ok = true
                            }
                            if (ok) {
                                root.autostartChecked = checked
                                snackbar.showMessage(checked ? qsTr("Autostart enabled.") : qsTr("Autostart disabled."), "success")
                            } else {
                                checked = !checked
                                snackbar.showMessage(qsTr("Failed to update autostart setting."), "error")
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true; spacing: 8
                RoButton {
                    text: qsTr("Clear thumbnail cache")
                    colors: root.colors
                    Layout.fillWidth: true
                    Accessible.name: qsTr("Clear thumbnail cache")
                    onClicked: {
                        if (libraryManager.clearThumbnailCache()) {
                            libraryManager.refresh()
                            snackbar.showMessage(qsTr("Thumbnail cache cleared."), "success")
                        }
                    }
                }
                RoButton {
                    text: qsTr("Reset to defaults"); variant: "dangerGhost"; colors: root.colors; Layout.fillWidth: true
                    Accessible.name: qsTr("Reset all settings to defaults")
                    onClicked: resetConfirmDialog.open(qsTr("Reset settings"), qsTr("Return all settings to factory defaults?"), true, function() { settingsManager.resetToDefaults(); snackbar.showMessage(qsTr("Settings reset."), "info") })
                }
            }
            Item { Layout.preferredHeight: 16 }
        }
    }

    ConfirmDialog { id: resetConfirmDialog; colors: root.colors }
    AppSnackbar { id: snackbar; colors: root.colors }
}
