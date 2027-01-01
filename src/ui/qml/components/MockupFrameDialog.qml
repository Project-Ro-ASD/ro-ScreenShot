import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

RoDialog {
    id: mockupDialog
    title: qsTr("Mockup Frame Export")
    modal: true
    width: 600
    height: 400
    anchors.centerIn: Overlay.overlay

    property int itemRow: -1
    property int selectedPreset: 0
    property int framePadding: 48
    signal exportRequested(int row, int preset, int padding)

    header: Rectangle {
        height: 52
        color: mockupDialog.shellColor
        radius: mockupDialog.surfaceRadius

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 18
            anchors.rightMargin: 18
            Text {
                text: qsTr("Mockup Frame Export")
                color: mockupDialog.textColor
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
            spacing: 16

            Text {
                text: qsTr("Background gradient preset:")
                color: mockupDialog.mutedTextColor
                font.pixelSize: 13
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                Repeater {
                    model: [
                        { name: "Sunset", c1: "#FF512F", c2: "#DD2476", idx: 0 },
                        { name: "Ocean", c1: "#2193b0", c2: "#6dd5ed", idx: 1 },
                        { name: "Cyberpunk", c1: "#8A2387", c2: "#F27121", idx: 2 },
                        { name: "Velvet", c1: "#1e130c", c2: "#9a8478", idx: 3 },
                        { name: "Emerald", c1: "#0ba360", c2: "#3cba92", idx: 4 },
                        { name: "Slate", c1: "#1e293b", c2: "#0f172a", idx: 5 }
                    ]

                    Button {
                        id: presetBtn
                        required property var modelData
                        flat: true
                        hoverEnabled: true
                        focusPolicy: Qt.StrongFocus
                        Layout.fillWidth: true
                        implicitHeight: 82
                        Accessible.name: qsTr("Preset %1").arg(presetBtn.modelData.name)
                        onClicked: mockupDialog.selectedPreset = presetBtn.modelData.idx

                        background: Rectangle {
                            radius: RoTokens.radiusSm
                            color: mockupDialog.selectedPreset === presetBtn.modelData.idx ? RoPalette.accentSoft : (presetBtn.hovered ? RoPalette.cardHover : "transparent")
                            border.color: presetBtn.activeFocus ? mockupDialog.accentColor : (mockupDialog.selectedPreset === presetBtn.modelData.idx ? mockupDialog.accentColor : "transparent")
                            border.width: (presetBtn.activeFocus || mockupDialog.selectedPreset === presetBtn.modelData.idx) ? RoTokens.focusRingWidth : 0
                        }

                        contentItem: ColumnLayout {
                            spacing: 6
                            Rectangle {
                                Layout.preferredWidth: 48
                                Layout.preferredHeight: 48
                                Layout.alignment: Qt.AlignHCenter
                                radius: 24
                                border.width: mockupDialog.selectedPreset === presetBtn.modelData.idx ? 2 : 1
                                border.color: mockupDialog.selectedPreset === presetBtn.modelData.idx ? RoPalette.accent : RoPalette.border

                                gradient: Gradient {
                                    GradientStop { position: 0.0; color: presetBtn.modelData.c1 }
                                    GradientStop { position: 1.0; color: presetBtn.modelData.c2 }
                                }
                            }
                            Text {
                                text: presetBtn.modelData.name
                                color: mockupDialog.selectedPreset === presetBtn.modelData.idx ? mockupDialog.textColor : mockupDialog.mutedTextColor
                                font.pixelSize: 11
                                font.bold: mockupDialog.selectedPreset === presetBtn.modelData.idx
                                horizontalAlignment: Text.AlignHCenter
                                Layout.fillWidth: true
                            }
                        }
                    }
                }
            }

            Text {
                text: qsTr("Frame padding: %1px").arg(paddingSlider.value.toFixed(0))
                color: mockupDialog.mutedTextColor
                font.pixelSize: 13
            }

            Slider {
                id: paddingSlider
                Layout.fillWidth: true
                from: 20
                to: 100
                value: mockupDialog.framePadding
                stepSize: 4
                Accessible.name: qsTr("Mockup frame padding")
                onMoved: mockupDialog.framePadding = Math.round(value)
            }

            Item { Layout.fillHeight: true }
        }
    }

    footer: DialogButtonBox {
        padding: 12
        background: Rectangle { color: mockupDialog.shellColor; radius: mockupDialog.surfaceRadius }
        RoButton {
            text: qsTr("Cancel")
            variant: "secondary"
            colors: mockupDialog.colors
            implicitHeight: 34
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
        RoButton {
            text: qsTr("Export mockup")
            variant: "primary"
            colors: mockupDialog.colors
            implicitHeight: 34
            DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            onClicked: {
                mockupDialog.exportRequested(mockupDialog.itemRow, mockupDialog.selectedPreset, mockupDialog.framePadding);
            }
        }
    }
}
