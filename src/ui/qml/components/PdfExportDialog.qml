import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

RoDialog {
    id: pdfDialog
    title: qsTr("Export PDF Report")
    modal: true
    width: 540
    height: 450
    anchors.centerIn: Overlay.overlay

    property int selectedCount: 0
    signal generateRequested(string title, string notes, string outputPath)

    FileDialog {
        id: savePdfDialog
        title: qsTr("Save PDF report")
        fileMode: FileDialog.SaveFile
        nameFilters: [qsTr("PDF Documents (*.pdf)")]
        currentFolder: (typeof settingsManager !== "undefined" && settingsManager && settingsManager.saveDirectory)
                       ? ("file://" + encodeURI(settingsManager.saveDirectory).replace(/#/g, "%23").replace(/\?/g, "%3F")) : ""
        onAccepted: {
            var p = decodeURIComponent(selectedFile.toString());
            if (p.startsWith("file://"))
                p = p.substring(7);
            if (p.length > 0)
                pathField.text = p;
        }
    }

    header: Rectangle {
        height: 52
        color: pdfDialog.shellColor
        radius: pdfDialog.surfaceRadius

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 18
            anchors.rightMargin: 18
            Text {
                text: qsTr("Export PDF Report (%1 images)").arg(pdfDialog.selectedCount)
                color: pdfDialog.textColor
                font.pixelSize: 15
                font.bold: true
                Layout.fillWidth: true
            }
        }
    }

    contentItem: Item {
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 16
            spacing: 12

            Text {
                text: qsTr("Report title:")
                color: pdfDialog.mutedTextColor
                font.pixelSize: 13
            }

            TextField {
                id: titleField
                Layout.fillWidth: true
                text: qsTr("ro-ScreenShot Report")
                color: pdfDialog.textColor
                placeholderTextColor: pdfDialog.mutedTextColor
                Accessible.name: qsTr("PDF report title")
                background: Rectangle {
                    implicitHeight: 36
                    color: pdfDialog.shellColor
                    radius: RoTokens.radiusSm
                    border.color: titleField.activeFocus ? pdfDialog.accentColor : pdfDialog.borderColor
                    border.width: titleField.activeFocus ? RoTokens.focusRingWidth : 1
                }
            }

            Text {
                text: qsTr("Notes / description:")
                color: pdfDialog.mutedTextColor
                font.pixelSize: 13
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 96
                color: pdfDialog.shellColor
                radius: RoTokens.radiusSm
                border.color: notesField.activeFocus ? pdfDialog.accentColor : pdfDialog.borderColor
                border.width: notesField.activeFocus ? RoTokens.focusRingWidth : 1

                ScrollView {
                    anchors.fill: parent
                    anchors.margins: 8
                    clip: true

                    TextEdit {
                        id: notesField
                        width: parent.width
                        color: pdfDialog.textColor
                        font.pixelSize: 12
                        wrapMode: TextEdit.Wrap
                        selectByMouse: true
                        Accessible.name: qsTr("PDF report notes")
                    }
                }
            }

            Text {
                text: qsTr("Output file:")
                color: pdfDialog.mutedTextColor
                font.pixelSize: 13
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                TextField {
                    id: pathField
                    Layout.fillWidth: true
                    text: ((typeof settingsManager !== "undefined" && settingsManager && settingsManager.saveDirectory) ? settingsManager.saveDirectory : "/tmp") + "/ro_screenshot_report.pdf"
                    color: pdfDialog.textColor
                    placeholderTextColor: pdfDialog.mutedTextColor
                    Accessible.name: qsTr("PDF output file path")
                    background: Rectangle {
                        implicitHeight: 36
                        color: pdfDialog.shellColor
                        radius: RoTokens.radiusSm
                        border.color: pathField.activeFocus ? pdfDialog.accentColor : pdfDialog.borderColor
                        border.width: pathField.activeFocus ? RoTokens.focusRingWidth : 1
                    }
                }

                RoButton {
                    text: qsTr("Browse")
                    colors: pdfDialog.colors
                    implicitHeight: 36
                    Accessible.name: qsTr("Browse for PDF output file")
                    onClicked: savePdfDialog.open()
                }
            }

            Item { Layout.fillHeight: true }
        }
    }

    footer: DialogButtonBox {
        padding: 12
        background: Rectangle { color: pdfDialog.shellColor; radius: pdfDialog.surfaceRadius }
        RoButton {
            text: qsTr("Cancel")
            variant: "secondary"
            colors: pdfDialog.colors
            implicitHeight: 34
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
        RoButton {
            text: qsTr("Generate PDF")
            variant: "primary"
            colors: pdfDialog.colors
            implicitHeight: 34
            enabled: pathField.text.trim().length > 0
            DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            onClicked: {
                pdfDialog.generateRequested(titleField.text, notesField.text, pathField.text.trim());
            }
        }
    }
}
