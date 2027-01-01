import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

RoDialog {
    id: diffDialog
    title: qsTr("Image Comparison (Diff)")
    modal: true
    width: 820
    height: 620
    anchors.centerIn: Overlay.overlay

    property string imagePathA: ""
    property string imagePathB: ""
    property real splitRatio: 0.5
    property var diffStats: ({})

    function toFileUrl(path) {
        if (!path || path.length === 0)
            return "";
        return "file://" + encodeURI(path).replace(/#/g, "%23").replace(/\?/g, "%3F");
    }

    header: Rectangle {
        height: 52
        color: diffDialog.shellColor
        radius: diffDialog.surfaceRadius

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 18
            anchors.rightMargin: 18
            spacing: 12

            Text {
                text: qsTr("Image Comparison (Diff)")
                color: diffDialog.textColor
                font.pixelSize: 15
                font.bold: true
                Layout.fillWidth: true
            }

            Text {
                visible: diffDialog.diffStats && diffDialog.diffStats.similarityPercent !== undefined
                text: (diffDialog.diffStats && diffDialog.diffStats.similarityPercent !== undefined)
                      ? qsTr("Similarity: %1%").arg(Number(diffDialog.diffStats.similarityPercent).toFixed(1))
                      : ""
                color: diffDialog.accentColor
                font.bold: true
                font.pixelSize: 13
            }

            Text {
                visible: diffDialog.diffStats && diffDialog.diffStats.differentPixels !== undefined
                text: (diffDialog.diffStats && diffDialog.diffStats.differentPixels !== undefined)
                      ? qsTr("Diff pixels: %1").arg(diffDialog.diffStats.differentPixels)
                      : ""
                color: diffDialog.mutedTextColor
                font.pixelSize: 12
            }
        }
    }

    contentItem: Item {
        Rectangle {
            id: canvasArea
            anchors.fill: parent
            anchors.margins: 16
            color: RoPalette.cardStrong
            border.color: canvasArea.activeFocus ? diffDialog.accentColor : diffDialog.borderColor
            border.width: canvasArea.activeFocus ? RoTokens.focusRingWidth : 1
            radius: RoTokens.radiusSm
            clip: true
            focus: true
            activeFocusOnTab: true
            Accessible.name: qsTr("Image comparison slider. Use left and right arrow keys to adjust split.")

            Keys.onLeftPressed: diffDialog.splitRatio = Math.max(0.05, diffDialog.splitRatio - 0.05)
            Keys.onRightPressed: diffDialog.splitRatio = Math.min(0.95, diffDialog.splitRatio + 0.05)

            // Image B (Background / Right)
            Image {
                id: imgB
                anchors.fill: parent
                source: diffDialog.toFileUrl(diffDialog.imagePathB)
                fillMode: Image.PreserveAspectFit
            }

            // Image A (Clipped Left side)
            Item {
                id: clipA
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                width: parent.width * diffDialog.splitRatio
                clip: true

                Image {
                    id: imgA
                    width: canvasArea.width
                    height: canvasArea.height
                    source: diffDialog.toFileUrl(diffDialog.imagePathA)
                    fillMode: Image.PreserveAspectFit
                }
            }

            // Labels A / B
            Rectangle {
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.margins: 10
                implicitWidth: labelA.implicitWidth + 14
                height: 22
                radius: RoTokens.radiusXs
                color: RoPalette.alpha(RoPalette.text, 0.82)
                Text { id: labelA; anchors.centerIn: parent; text: qsTr("Before (A)"); color: RoPalette.card; font.pixelSize: 10; font.bold: true }
            }
            Rectangle {
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 10
                implicitWidth: labelB.implicitWidth + 14
                height: 22
                radius: RoTokens.radiusXs
                color: RoPalette.alpha(RoPalette.text, 0.82)
                Text { id: labelB; anchors.centerIn: parent; text: qsTr("After (B)"); color: RoPalette.card; font.pixelSize: 10; font.bold: true }
            }

            // Splitter line & handle
            Rectangle {
                id: dividerLine
                x: parent.width * diffDialog.splitRatio - 1
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                width: 2
                color: diffDialog.accentColor

                Rectangle {
                    anchors.centerIn: parent
                    width: 28
                    height: 28
                    radius: 14
                    color: diffDialog.accentColor
                    border.color: RoPalette.selectionText
                    border.width: 2

                    Text {
                        anchors.centerIn: parent
                        text: "↔"
                        color: RoPalette.selectionText
                        font.bold: true
                    }
                }
            }

            MouseArea {
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.SplitHCursor
                onPositionChanged: function(mouse) {
                    if (pressed) {
                        diffDialog.splitRatio = Math.max(0.05, Math.min(0.95, mouse.x / width));
                    }
                }
                onPressed: function(mouse) {
                    canvasArea.forceActiveFocus();
                    diffDialog.splitRatio = Math.max(0.05, Math.min(0.95, mouse.x / width));
                }
            }
        }
    }

    footer: DialogButtonBox {
        padding: 12
        background: Rectangle { color: diffDialog.shellColor; radius: diffDialog.surfaceRadius }
        RoButton {
            text: qsTr("Close")
            variant: "secondary"
            colors: diffDialog.colors
            implicitHeight: 34
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
    }
}
