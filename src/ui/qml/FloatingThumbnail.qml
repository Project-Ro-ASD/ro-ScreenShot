import "components"
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Window {
    id: toastWindow
    width: 360
    height: 124
    flags: Qt.Window | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.SubWindow
    color: "transparent"

    property string imagePath: ""
    property string fileName: ""
    readonly property bool hasFile: imagePath.length > 0

    x: Screen.virtualX + Screen.desktopAvailableWidth - width - 24
    y: Screen.virtualY + Screen.desktopAvailableHeight - height - 40

    Shortcut {
        sequence: "Escape"
        onActivated: toastWindow.dismiss()
    }
    Timer {
        id: hideTimer
        interval: 5200
        repeat: false
        onTriggered: toastWindow.dismiss()
    }

    function encodeFileUrl(localPath) {
        if (!localPath || localPath.length === 0)
            return "";
        return "file://" + encodeURI(localPath).replace(/#/g, "%23").replace(/\?/g, "%3F");
    }

    function openCurrentFileInFolder() {
        const targetPath = toastWindow.imagePath;
        if (targetPath.length > 0 && typeof libraryManager !== "undefined" && libraryManager) {
            const total = libraryManager.count;
            for (let i = 0; i < total; ++i) {
                if (libraryManager.getFilePath(i) === targetPath) {
                    libraryManager.openInFolder(i);
                    return;
                }
            }
            const lastSlash = targetPath.lastIndexOf("/");
            if (lastSlash > 0) {
                const folderPath = targetPath.substring(0, lastSlash);
                Qt.openUrlExternally(encodeFileUrl(folderPath));
                return;
            }
        }
        if (typeof settingsManager !== "undefined" && settingsManager) {
            settingsManager.openSaveDirectory();
        }
    }

    function showToast(path, name) {
        imagePath = path || "";
        fileName = name || qsTr("Screenshot");
        visible = true;
        hideTimer.restart();
    }
    function dismiss() {
        hideTimer.stop();
        visible = false;
    }

    Rectangle {
        anchors.fill: parent
        radius: RoTokens.radiusLg
        color: RoPalette.card
        border.color: RoPalette.border
        border.width: 1

        HoverHandler {
            onHoveredChanged: {
                if (hovered)
                    hideTimer.stop();
                else
                    hideTimer.restart();
            }
        }

        RowLayout {
            anchors.fill: parent
            anchors.margins: 12
            spacing: 12
            Rectangle {
                Layout.preferredWidth: 100
                Layout.preferredHeight: 100
                radius: RoTokens.radiusMd
                color: RoPalette.cardStrong
                border.color: RoPalette.border
                border.width: 1
                clip: true
                Image {
                    anchors.fill: parent
                    source: toastWindow.encodeFileUrl(toastWindow.imagePath)
                    sourceSize: Qt.size(200, 200)
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    cache: false
                }
                Rectangle {
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.margins: 7
                    width: 8
                    height: 8
                    radius: 4
                    color: RoPalette.success
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 5
                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        text: qsTr("Capture complete")
                        color: RoPalette.text
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                        Layout.fillWidth: true
                    }
                    Button {
                        id: dismissBtn
                        text: "×"
                        hoverEnabled: true
                        focusPolicy: Qt.StrongFocus
                        implicitWidth: 28
                        implicitHeight: 28
                        Accessible.name: qsTr("Dismiss capture preview")
                        onClicked: toastWindow.dismiss()
                        contentItem: Text {
                            text: dismissBtn.text
                            color: RoPalette.textMuted
                            font.pixelSize: 18
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        background: Rectangle {
                            radius: RoTokens.radiusSm
                            color: dismissBtn.hovered ? RoPalette.cardHover : "transparent"
                            border.color: dismissBtn.activeFocus ? RoPalette.accent : "transparent"
                            border.width: dismissBtn.activeFocus ? RoTokens.focusRingWidth : 0
                        }
                    }
                }
                Text {
                    text: toastWindow.fileName
                    color: RoPalette.textMuted
                    font.pixelSize: 11
                    elide: Text.ElideMiddle
                    Layout.fillWidth: true
                }
                Item {
                    Layout.fillHeight: true
                }
                RowLayout {
                    spacing: 7
                    RoButton {
                        text: qsTr("Copy")
                        variant: "primary"
                        implicitHeight: 30
                        leftPadding: 12
                        rightPadding: 12
                        radiusValue: RoTokens.radiusSm
                        Accessible.name: qsTr("Copy screenshot to clipboard")
                        onClicked: {
                            captureEngine.copyImageToClipboard(toastWindow.imagePath);
                            toastWindow.dismiss();
                        }
                    }
                    RoButton {
                        visible: toastWindow.hasFile
                        text: qsTr("Open folder")
                        variant: "secondary"
                        implicitHeight: 30
                        leftPadding: 12
                        rightPadding: 12
                        radiusValue: RoTokens.radiusSm
                        Accessible.name: qsTr("Open screenshot folder")
                        onClicked: {
                            toastWindow.openCurrentFileInFolder();
                            toastWindow.dismiss();
                        }
                    }
                }
            }
        }
    }
}
