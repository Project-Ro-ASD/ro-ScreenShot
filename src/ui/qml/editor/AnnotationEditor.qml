import "../components"
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: editorRoot

    property string imagePath: ""
    property string exportError: ""
    property var colors: RoPalette

    signal closed()
    signal saved(string newPath)

    anchors.fill: parent
    color: (colors && colors.window) ? colors.window : RoPalette.canvas
    visible: opacity > 0.0
    opacity: 0.0
    z: 1000
    focus: visible

    onVisibleChanged: {
        if (visible)
            editorRoot.forceActiveFocus()
    }

    Behavior on opacity { NumberAnimation { duration: RoTokens.motionFastMs * RoMotionScale.factor } }

    Keys.onEscapePressed: {
        if (editorRoot.visible && !canvas.textEditing)
            editorRoot.close()
    }

    Shortcut {
        sequences: [StandardKey.Undo, "Ctrl+Z"]
        enabled: editorRoot.visible && !canvas.textEditing
        onActivated: canvas.undo()
    }

    Shortcut {
        sequences: [StandardKey.Redo, "Ctrl+Y", "Ctrl+Shift+Z"]
        enabled: editorRoot.visible && !canvas.textEditing
        onActivated: canvas.redo()
    }

    Shortcut {
        sequences: [StandardKey.Save, "Ctrl+S"]
        enabled: editorRoot.visible && !canvas.textEditing
        onActivated: editorRoot.saveAnnotated()
    }

    Shortcut {
        sequences: ["Delete", "Backspace"]
        enabled: editorRoot.visible && !canvas.textEditing && canvas.selectedIndex >= 0
        onActivated: canvas.deleteSelected()
    }

    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        preventStealing: true
    }

    function open(filePath) {
        exportError = ""
        imagePath = filePath
        canvas.reset()
        canvas.imageSource = filePath
        opacity = 1.0
    }

    function close() {
        if (canvas.textEditing)
            canvas.cancelTextInput()
        exportError = ""
        opacity = 0.0
        closed()
    }

    function saveAnnotated() {
        const payload = canvas.exportData()
        const exportResult = libraryManager.exportAnnotatedImage(
            editorRoot.imagePath,
            payload.dataUrl,
            payload.viewportX,
            payload.viewportY,
            payload.viewportWidth,
            payload.viewportHeight,
            payload.canvasSize,
            payload.hasCrop ? payload.cropRect : Qt.rect(0, 0, 0, 0)
        )
        if (exportResult && exportResult.success) {
            editorRoot.exportError = ""
            editorRoot.saved(exportResult.path)
            editorRoot.close()
        } else {
            editorRoot.exportError = (exportResult && exportResult.error)
                ? exportResult.error
                : qsTr("Failed to save annotated image.")
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            Text { text: qsTr("Annotate"); color: (editorRoot.colors && editorRoot.colors.text) ? editorRoot.colors.text : RoPalette.text; font.pixelSize: 16; font.bold: true; Layout.fillWidth: true }
            Text { text: editorRoot.imagePath.split("/").pop(); color: (editorRoot.colors && editorRoot.colors.placeholder) ? editorRoot.colors.placeholder : RoPalette.placeholder; font.pixelSize: 11; elide: Text.ElideMiddle; Layout.preferredWidth: 300; horizontalAlignment: Text.AlignRight }
        }

        InlineStatus {
            Layout.fillWidth: true
            visible: editorRoot.exportError.length > 0
            status: "error"
            text: editorRoot.exportError
            colors: editorRoot.colors
        }

        EditorToolbar {
            id: toolbar
            Layout.fillWidth: true
            colors: editorRoot.colors
            canUndo: canvas.undoStack.length > 0
            canRedo: canvas.redoStack.length > 0
            canClear: canvas.annotations.length > 0 || canvas.hasCrop
            onToolSelected: function(tool) { canvas.currentTool = tool }
            onColorSelected: function(col) { canvas.strokeColor = col }
            onUndoRequested: canvas.undo()
            onRedoRequested: canvas.redo()
            onClearRequested: canvas.clear()
            onCloseRequested: editorRoot.close()
            onSaveRequested: editorRoot.saveAnnotated()
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: (editorRoot.colors && editorRoot.colors.card) ? editorRoot.colors.card : RoPalette.card
            border.color: (editorRoot.colors && editorRoot.colors.border) ? editorRoot.colors.border : RoPalette.border
            border.width: 1
            radius: RoTokens.radiusMd
            clip: true
            EditorCanvas {
                id: canvas
                anchors.fill: parent
                anchors.margins: 1
                currentTool: toolbar.currentTool
                strokeColor: toolbar.selectedColor
            }
        }
    }
}
