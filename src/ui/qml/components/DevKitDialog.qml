import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

RoDialog {
    id: devKitDialog
    title: qsTr("DevKit OCR & Color Palette")
    modal: true
    width: 680
    height: 540
    anchors.centerIn: Overlay.overlay

    property int itemRow: -1
    property string tableFormat: "markdown"
    property var paletteData: []
    property string extractedTableText: ""
    property string copyFeedback: ""

    signal formatChangedRequested(int row, string format)

    Timer {
        id: feedbackTimer
        interval: 2200
        onTriggered: devKitDialog.copyFeedback = ""
    }

    function notifyCopied(msg) {
        copyFeedback = msg;
        feedbackTimer.restart();
    }

    header: Rectangle {
        height: 52
        color: devKitDialog.shellColor
        radius: devKitDialog.surfaceRadius

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 18
            anchors.rightMargin: 18

            Text {
                text: qsTr("DevKit OCR & Color Palette")
                color: devKitDialog.textColor
                font.pixelSize: 15
                font.bold: true
                Layout.fillWidth: true
            }

            Text {
                visible: devKitDialog.copyFeedback.length > 0
                text: devKitDialog.copyFeedback
                color: RoPalette.success
                font.pixelSize: 12
                font.bold: true
            }
        }
    }

    contentItem: Item {
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 16
            spacing: 14

            RowLayout {
                Layout.fillWidth: true
                Text {
                    text: qsTr("Tailwind CSS Color Palette")
                    color: devKitDialog.accentColor
                    font.bold: true
                    font.pixelSize: 13
                    Layout.fillWidth: true
                }
                Text {
                    text: qsTr("Click any swatch to copy hex")
                    color: devKitDialog.mutedTextColor
                    font.pixelSize: 11
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Text {
                    visible: !devKitDialog.paletteData || devKitDialog.paletteData.length === 0
                    text: qsTr("No dominant colors extracted.")
                    color: devKitDialog.mutedTextColor
                    font.pixelSize: 12
                }

                Repeater {
                    model: devKitDialog.paletteData
                    Button {
                        id: swatchBtn
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.maximumWidth: 102
                        implicitHeight: 82
                        padding: 6
                        hoverEnabled: true
                        focusPolicy: Qt.StrongFocus
                        Accessible.name: qsTr("Copy color %1").arg(swatchBtn.modelData.hex || "")
                        onClicked: {
                            if (typeof captureEngine !== "undefined" && captureEngine && swatchBtn.modelData.hex) {
                                captureEngine.copyTextToClipboard(swatchBtn.modelData.hex);
                                devKitDialog.notifyCopied(qsTr("Copied %1").arg(swatchBtn.modelData.hex));
                            }
                        }
                        background: Rectangle {
                            radius: RoTokens.radiusSm
                            color: swatchBtn.hovered ? RoPalette.cardHover : devKitDialog.shellColor
                            border.color: swatchBtn.activeFocus ? devKitDialog.accentColor : devKitDialog.borderColor
                            border.width: swatchBtn.activeFocus ? RoTokens.focusRingWidth : 1
                        }
                        contentItem: ColumnLayout {
                            spacing: 4
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 34
                                radius: RoTokens.radiusXs
                                color: swatchBtn.modelData.hex || RoPalette.cardStrong
                                border.color: devKitDialog.borderColor
                                border.width: 1
                            }
                            Text {
                                text: swatchBtn.modelData.hex || ""
                                color: devKitDialog.textColor
                                font.pixelSize: 10
                                font.bold: true
                                font.family: "monospace"
                                horizontalAlignment: Text.AlignHCenter
                                Layout.fillWidth: true
                            }
                            Text {
                                text: swatchBtn.modelData.tailwindName || ""
                                color: devKitDialog.mutedTextColor
                                font.pixelSize: 9
                                elide: Text.ElideRight
                                horizontalAlignment: Text.AlignHCenter
                                Layout.fillWidth: true
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Text {
                    text: qsTr("Extracted OCR Table / Text")
                    color: devKitDialog.accentColor
                    font.bold: true
                    font.pixelSize: 13
                    Layout.fillWidth: true
                }

                Repeater {
                    model: [
                        { id: "markdown", label: "Markdown" },
                        { id: "csv", label: "CSV" },
                        { id: "json", label: "JSON" }
                    ]
                    delegate: Button {
                        id: fmtBtn
                        required property var modelData
                        text: fmtBtn.modelData.label
                        checkable: true
                        checked: devKitDialog.tableFormat === fmtBtn.modelData.id
                        hoverEnabled: true
                        focusPolicy: Qt.StrongFocus
                        Accessible.name: qsTr("Format as %1").arg(fmtBtn.modelData.label)
                        onClicked: {
                            devKitDialog.tableFormat = fmtBtn.modelData.id;
                            if (devKitDialog.itemRow >= 0 && typeof libraryManager !== "undefined" && libraryManager) {
                                devKitDialog.extractedTableText = libraryManager.extractTableFromItem(devKitDialog.itemRow, fmtBtn.modelData.id);
                            }
                            devKitDialog.formatChangedRequested(devKitDialog.itemRow, fmtBtn.modelData.id);
                        }
                        contentItem: Text {
                            text: fmtBtn.text
                            color: fmtBtn.checked ? RoPalette.selectionText : devKitDialog.mutedTextColor
                            font.pixelSize: 11
                            font.bold: fmtBtn.checked
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        background: Rectangle {
                            implicitWidth: 70
                            implicitHeight: 26
                            radius: RoTokens.radiusXs
                            color: fmtBtn.checked ? RoPalette.accent : (fmtBtn.hovered ? RoPalette.cardHover : devKitDialog.shellColor)
                            border.color: fmtBtn.activeFocus ? devKitDialog.accentColor : devKitDialog.borderColor
                            border.width: fmtBtn.activeFocus ? RoTokens.focusRingWidth : 1
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: devKitDialog.shellColor
                radius: RoTokens.radiusSm
                border.color: devKitDialog.borderColor
                border.width: 1

                ScrollView {
                    anchors.fill: parent
                    anchors.margins: 8
                    clip: true

                    TextEdit {
                        width: parent.width
                        text: devKitDialog.extractedTableText.length > 0
                              ? devKitDialog.extractedTableText
                              : qsTr("No tabular text detected in this screenshot.")
                        readOnly: true
                        color: devKitDialog.extractedTableText.length > 0 ? devKitDialog.textColor : devKitDialog.mutedTextColor
                        font.family: "monospace"
                        font.pixelSize: 12
                        wrapMode: TextEdit.Wrap
                        selectByMouse: true
                        Accessible.name: qsTr("Extracted OCR table content")
                    }
                }
            }
        }
    }

    footer: DialogButtonBox {
        padding: 12
        background: Rectangle { color: devKitDialog.shellColor; radius: devKitDialog.surfaceRadius }
        RoButton {
            text: qsTr("Copy to clipboard")
            variant: "primary"
            colors: devKitDialog.colors
            implicitHeight: 34
            enabled: devKitDialog.extractedTableText.length > 0
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            onClicked: {
                if (typeof captureEngine !== "undefined" && captureEngine) {
                    captureEngine.copyTextToClipboard(devKitDialog.extractedTableText);
                    devKitDialog.notifyCopied(qsTr("Copied text"));
                }
            }
        }
        RoButton {
            text: qsTr("Close")
            variant: "secondary"
            colors: devKitDialog.colors
            implicitHeight: 34
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
    }
}
