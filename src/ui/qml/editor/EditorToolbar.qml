import "../components"
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: toolbar

    property int currentTool: 5
    property color selectedColor: "#C4475D"
    property real strokeWidth: 3.0
    property bool canUndo: false
    property bool canRedo: false
    property bool canClear: false
    property var colors: RoPalette

    signal toolSelected(int tool)
    signal colorSelected(color col)
    signal strokeWidthSelected(real width)
    signal undoRequested
    signal redoRequested
    signal clearRequested
    signal saveRequested
    signal closeRequested

    readonly property color resolvedCard: (colors && colors.card) ? colors.card : RoPalette.card
    readonly property color resolvedBorder: (colors && colors.border) ? colors.border : RoPalette.border
    readonly property color resolvedText: (colors && colors.text) ? colors.text : RoPalette.text
    readonly property color resolvedTextSoft: (colors && colors.textSoft) ? colors.textSoft : RoPalette.textMuted
    readonly property color resolvedHover: (colors && colors.cardHover) ? colors.cardHover : RoPalette.cardHover
    readonly property color resolvedAccent: (colors && colors.accent) ? colors.accent : RoPalette.accent
    readonly property color resolvedDisabledGlyph: RoPalette.alpha(resolvedText, 0.52)

    height: 48
    color: resolvedCard
    border.color: resolvedBorder
    border.width: 1
    radius: 10

    readonly property var tools: [
        { id: 0, label: qsTr("Select"), short: "S" },
        { id: 1, label: qsTr("Crop"), short: "C" },
        { id: 2, label: qsTr("Pen"), short: "P" },
        { id: 3, label: qsTr("Highlight"), short: "H" },
        { id: 4, label: qsTr("Line"), short: "L" },
        { id: 5, label: qsTr("Arrow"), short: "A" },
        { id: 6, label: qsTr("Rectangle"), short: "R" },
        { id: 7, label: qsTr("Ellipse"), short: "O" },
        { id: 8, label: qsTr("Text"), short: "T" },
        { id: 9, label: qsTr("Blur"), short: "B" },
        { id: 10, label: qsTr("Step"), short: "1" }
    ]

    readonly property var colorPalette: ["#C4475D", "#D79A32", "#20B58A", "#5A5FE8", "#8B6DE9", "#D05FA2", "#1B1F2A", "#FFFFFF"]

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 10
        anchors.rightMargin: 10
        spacing: 4

        Repeater {
            model: toolbar.tools
            delegate: Button {
                id: toolBtn
                required property var modelData
                text: modelData.short
                checkable: true
                checked: toolbar.currentTool === modelData.id
                focusPolicy: Qt.StrongFocus
                Accessible.name: modelData.label
                onClicked: {
                    toolbar.currentTool = modelData.id;
                    toolbar.toolSelected(modelData.id);
                }
                contentItem: Text {
                    text: toolBtn.text
                    color: toolBtn.checked ? RoPalette.selectionText : toolbar.resolvedTextSoft
                    font.pixelSize: 12
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    implicitWidth: 30
                    implicitHeight: 30
                    radius: 7
                    color: toolBtn.checked
                        ? toolbar.resolvedAccent
                        : (toolBtn.hovered ? toolbar.resolvedHover : "transparent")
                    border.color: toolBtn.activeFocus ? toolbar.resolvedAccent : "transparent"
                    border.width: toolBtn.activeFocus ? RoTokens.focusRingWidth : 0
                }
                ToolTip.visible: hovered
                ToolTip.text: modelData.label
                ToolTip.delay: 300
            }
        }

        Rectangle {
            Layout.preferredWidth: 1
            Layout.preferredHeight: 22
            color: toolbar.resolvedBorder
        }

        RowLayout {
            spacing: 5
            Repeater {
                model: toolbar.colorPalette
                delegate: Rectangle {
                    id: swatch
                    required property string modelData
                    Layout.preferredWidth: 18
                    Layout.preferredHeight: 18
                    radius: 9
                    color: modelData
                    border.color: Qt.colorEqual(toolbar.selectedColor, modelData) ? toolbar.resolvedText : toolbar.resolvedBorder
                    border.width: Qt.colorEqual(toolbar.selectedColor, modelData) ? 2 : 1
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Stroke color %1").arg(modelData)
                    MouseArea {
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            toolbar.selectedColor = swatch.modelData;
                            toolbar.colorSelected(swatch.modelData);
                        }
                    }
                }
            }
        }

        Rectangle {
            Layout.preferredWidth: 1
            Layout.preferredHeight: 22
            color: toolbar.resolvedBorder
        }

        Button {
            id: undoBtn
            text: "↶"
            enabled: toolbar.canUndo
            focusPolicy: Qt.StrongFocus
            Accessible.name: qsTr("Undo")
            onClicked: toolbar.undoRequested()
            contentItem: Text {
                text: undoBtn.text
                color: undoBtn.enabled ? toolbar.resolvedText : toolbar.resolvedDisabledGlyph
                font.pixelSize: 15
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle {
                implicitWidth: 30
                implicitHeight: 30
                radius: 7
                color: undoBtn.hovered && undoBtn.enabled ? toolbar.resolvedHover : "transparent"
                border.color: undoBtn.activeFocus ? toolbar.resolvedAccent : "transparent"
                border.width: undoBtn.activeFocus ? RoTokens.focusRingWidth : 0
            }
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Undo (Ctrl+Z)")
            ToolTip.delay: 300
        }
        Button {
            id: redoBtn
            text: "↷"
            enabled: toolbar.canRedo
            focusPolicy: Qt.StrongFocus
            Accessible.name: qsTr("Redo")
            onClicked: toolbar.redoRequested()
            contentItem: Text {
                text: redoBtn.text
                color: redoBtn.enabled ? toolbar.resolvedText : toolbar.resolvedDisabledGlyph
                font.pixelSize: 15
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle {
                implicitWidth: 30
                implicitHeight: 30
                radius: 7
                color: redoBtn.hovered && redoBtn.enabled ? toolbar.resolvedHover : "transparent"
                border.color: redoBtn.activeFocus ? toolbar.resolvedAccent : "transparent"
                border.width: redoBtn.activeFocus ? RoTokens.focusRingWidth : 0
            }
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Redo (Ctrl+Y)")
            ToolTip.delay: 300
        }
        Button {
            id: clearBtn
            text: qsTr("Clear")
            enabled: toolbar.canClear
            focusPolicy: Qt.StrongFocus
            Accessible.name: qsTr("Clear annotations")
            onClicked: toolbar.clearRequested()
            contentItem: Text {
                text: clearBtn.text
                color: clearBtn.enabled ? toolbar.resolvedTextSoft : toolbar.resolvedDisabledGlyph
                font.pixelSize: 12
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle {
                implicitWidth: 52
                implicitHeight: 30
                radius: 7
                color: clearBtn.hovered && clearBtn.enabled ? toolbar.resolvedHover : "transparent"
                border.color: clearBtn.activeFocus ? toolbar.resolvedAccent : "transparent"
                border.width: clearBtn.activeFocus ? RoTokens.focusRingWidth : 0
            }
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Clear all annotations")
            ToolTip.delay: 300
        }

        Item {
            Layout.fillWidth: true
        }

        Button {
            id: saveBtn
            text: qsTr("Save")
            focusPolicy: Qt.StrongFocus
            Accessible.name: qsTr("Save annotated image")
            onClicked: toolbar.saveRequested()
            contentItem: Text {
                text: saveBtn.text
                color: RoPalette.selectionText
                font.bold: true
                font.pixelSize: 12
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle {
                implicitWidth: 84
                implicitHeight: 34
                radius: 10
                color: saveBtn.hovered ? RoPalette.accentHover : RoPalette.accent
                border.color: saveBtn.activeFocus ? RoPalette.accentSoft : "transparent"
                border.width: saveBtn.activeFocus ? RoTokens.focusRingWidth : 0
            }
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Save annotated image (Ctrl+S)")
            ToolTip.delay: 300
        }
        Button {
            id: closeBtn
            text: "✕"
            focusPolicy: Qt.StrongFocus
            Accessible.name: qsTr("Close annotation editor")
            onClicked: toolbar.closeRequested()
            contentItem: Text {
                text: closeBtn.text
                color: toolbar.resolvedTextSoft
                font.pixelSize: 13
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle {
                implicitWidth: 32
                implicitHeight: 32
                radius: RoTokens.radiusSm
                color: closeBtn.hovered ? toolbar.resolvedHover : "transparent"
                border.color: closeBtn.activeFocus ? toolbar.resolvedAccent : "transparent"
                border.width: closeBtn.activeFocus ? RoTokens.focusRingWidth : 0
            }
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Close (Esc)")
            ToolTip.delay: 300
        }
    }
}
