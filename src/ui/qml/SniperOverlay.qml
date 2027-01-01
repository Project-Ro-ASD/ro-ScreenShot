import "components"
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Window {
    id: sniperWindow
    flags: Qt.Window | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.MaximizeUsingFullscreenGeometryHint
    visibility: Window.FullScreen
    color: "transparent"

    property real startX: 0
    property real startY: 0
    property real currentX: 0
    property real currentY: 0
    property bool isSelecting: false
    property bool isAdjusting: false
    property bool hasSelection: false
    property bool colorPickerOnly: false
    property int sourceFrameWidth: 0
    property int sourceFrameHeight: 0
    property bool shiftHeld: false
    property bool ctrlHeld: false
    property bool showRulers: true
    property var lastValidSelection: null

    readonly property bool lockSquare: shiftHeld && isSelecting
    readonly property bool lock16to9: ctrlHeld && isSelecting
    readonly property bool loupeActive: colorPickerOnly || settingsManager.magnifierEnabled

    property real rawSelW: Math.abs(currentX - startX)
    property real rawSelH: Math.abs(currentY - startY)
    property real _unclampedW: lockSquare ? Math.max(rawSelW, rawSelH) : rawSelW
    property real _unclampedH: lockSquare ? Math.max(rawSelW, rawSelH) : (lock16to9 ? (rawSelW * 9.0 / 16.0) : rawSelH)
    property real _rawX: currentX >= startX ? startX : startX - _unclampedW
    property real _rawY: currentY >= startY ? startY : startY - _unclampedH
    property real selX: Math.max(0, Math.min(width, _rawX))
    property real selY: Math.max(0, Math.min(height, _rawY))
    property real selW: Math.max(0, Math.min(width - selX, (_rawX + _unclampedW) - selX))
    property real selH: Math.max(0, Math.min(height - selY, (_rawY + _unclampedH) - selY))

    readonly property real sourceScaleX: sourceFrameWidth > 0 && width > 0 ? sourceFrameWidth / width : 1
    readonly property real sourceScaleY: sourceFrameHeight > 0 && height > 0 ? sourceFrameHeight / height : 1
    readonly property string sampledColor: (loupeActive && !hasSelection)
        ? captureEngine.colorAt(Math.round(mouseArea.mouseX * sourceScaleX), Math.round(mouseArea.mouseY * sourceScaleY))
        : ""

    function recordValidSelection() {
        if (hasSelection && selW > 2 && selH > 2) {
            lastValidSelection = {
                startX: selX,
                startY: selY,
                currentX: selX + selW,
                currentY: selY + selH,
                timestamp: Date.now()
            };
        }
    }

    function pickColorAt(px, py) {
        var ok = captureEngine.copyColorAt(Math.round(px * sourceScaleX), Math.round(py * sourceScaleY));
        if (colorPickerOnly && !ok) {
            captureEngine.cancelCapture();
        }
    }

    Item {
        id: keyboardController
        focus: true
        Component.onCompleted: forceActiveFocus()
        Keys.onEscapePressed: captureEngine.cancelCapture()
        Keys.onReturnPressed: {
            if (sniperWindow.colorPickerOnly) {
                sniperWindow.pickColorAt(mouseArea.mouseX, mouseArea.mouseY);
            } else {
                sniperWindow.confirmCapture("");
            }
        }
        Keys.onEnterPressed: {
            if (sniperWindow.colorPickerOnly) {
                sniperWindow.pickColorAt(mouseArea.mouseX, mouseArea.mouseY);
            } else {
                sniperWindow.confirmCapture("");
            }
        }
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Shift) {
                sniperWindow.shiftHeld = true;
            } else if (event.key === Qt.Key_Control) {
                sniperWindow.ctrlHeld = true;
            } else if (event.key === Qt.Key_R) {
                sniperWindow.showRulers = !sniperWindow.showRulers;
                event.accepted = true;
                return;
            } else if (event.key === Qt.Key_C && !sniperWindow.hasSelection) {
                sniperWindow.pickColorAt(mouseArea.mouseX, mouseArea.mouseY);
                event.accepted = true;
                return;
            }
            if (sniperWindow.colorPickerOnly || !sniperWindow.hasSelection)
                return;
            const resize = (event.modifiers & Qt.ShiftModifier) !== 0;
            if (event.key === Qt.Key_Left) {
                sniperWindow.adjustSelection(-1, 0, resize);
                event.accepted = true;
            } else if (event.key === Qt.Key_Right) {
                sniperWindow.adjustSelection(1, 0, resize);
                event.accepted = true;
            } else if (event.key === Qt.Key_Up) {
                sniperWindow.adjustSelection(0, -1, resize);
                event.accepted = true;
            } else if (event.key === Qt.Key_Down) {
                sniperWindow.adjustSelection(0, 1, resize);
                event.accepted = true;
            }
        }
        Keys.onReleased: event => {
            if (event.key === Qt.Key_Shift)
                sniperWindow.shiftHeld = false;
            else if (event.key === Qt.Key_Control)
                sniperWindow.ctrlHeld = false;
        }
    }

    function adjustSelection(dx, dy, resize) {
        if (resize) {
            const curX = selX;
            const curY = selY;
            const nextW = Math.max(4, Math.min(width - curX, selW + dx));
            const nextH = Math.max(4, Math.min(height - curY, selH + dy));
            startX = curX;
            startY = curY;
            currentX = curX + nextW;
            currentY = curY + nextH;
            recordValidSelection();
            return;
        }
        const nextX = Math.max(0, Math.min(width - selW, selX + dx));
        const nextY = Math.max(0, Math.min(height - selH, selY + dy));
        const w = selW;
        const h = selH;
        startX = nextX;
        startY = nextY;
        currentX = nextX + w;
        currentY = nextY + h;
        recordValidSelection();
    }

    function confirmCapture(action) {
        if (colorPickerOnly) {
            pickColorAt(mouseArea.mouseX, mouseArea.mouseY);
            return;
        }
        if (hasSelection && selW > 2 && selH > 2) {
            captureEngine.processRegionSelected(
                Math.round(selX * sourceScaleX),
                Math.round(selY * sourceScaleY),
                Math.round(selW * sourceScaleX),
                Math.round(selH * sourceScaleY),
                action || ""
            );
        } else {
            captureEngine.cancelCapture();
        }
    }

    // The window instance is reused between captures. A new frame must always
    // start as a fresh selection session rather than inheriting old handles.
    function prepareForNewFrame() {
        startX = 0;
        startY = 0;
        currentX = 0;
        currentY = 0;
        isSelecting = false;
        isAdjusting = false;
        hasSelection = false;
        colorPickerOnly = false;
        shiftHeld = false;
        ctrlHeld = false;
        lastValidSelection = null;
        keyboardController.forceActiveFocus();
    }

    Image {
        id: frozenImage
        anchors.fill: parent
        source: captureEngine.frozenFramePath
                ? ("file://" + encodeURI(captureEngine.frozenFramePath).replace(/#/g, "%23").replace(/\?/g, "%3F"))
                : ""
        fillMode: Image.Stretch
        cache: false
    }

    Canvas {
        id: rulerCanvas
        anchors.fill: parent
        visible: sniperWindow.showRulers && !sniperWindow.hasSelection
        onPaint: {
            const ctx = getContext("2d");
            if (!ctx)
                return;
            ctx.clearRect(0, 0, width, height);
            ctx.strokeStyle = "rgba(255,255,255,0.25)";
            ctx.fillStyle = "rgba(255,255,255,0.55)";
            ctx.font = "9px monospace";
            for (let x = 0; x < width; x += 50) {
                ctx.beginPath();
                ctx.moveTo(x, 0);
                ctx.lineTo(x, (x % 100 === 0) ? 12 : 7);
                ctx.stroke();
                if (x % 100 === 0 && x > 0)
                    ctx.fillText(x.toString(), x + 3, 11);
            }
            for (let y = 0; y < height; y += 50) {
                ctx.beginPath();
                ctx.moveTo(0, y);
                ctx.lineTo((y % 100 === 0) ? 12 : 7, y);
                ctx.stroke();
                if (y % 100 === 0 && y > 0)
                    ctx.fillText(y.toString(), 3, y + 10);
            }
        }
    }

    Item {
        anchors.fill: parent
        visible: sniperWindow.hasSelection && !sniperWindow.colorPickerOnly
        Rectangle {
            x: 0
            y: 0
            width: parent.width
            height: sniperWindow.selY
            color: RoPalette.alpha(RoPalette.scrim, 0.600)
        }
        Rectangle {
            x: 0
            y: sniperWindow.selY + sniperWindow.selH
            width: parent.width
            height: parent.height - (sniperWindow.selY + sniperWindow.selH)
            color: RoPalette.alpha(RoPalette.scrim, 0.600)
        }
        Rectangle {
            x: 0
            y: sniperWindow.selY
            width: sniperWindow.selX
            height: sniperWindow.selH
            color: RoPalette.alpha(RoPalette.scrim, 0.600)
        }
        Rectangle {
            x: sniperWindow.selX + sniperWindow.selW
            y: sniperWindow.selY
            width: parent.width - (sniperWindow.selX + sniperWindow.selW)
            height: sniperWindow.selH
            color: RoPalette.alpha(RoPalette.scrim, 0.600)
        }
    }
    Rectangle {
        anchors.fill: parent
        color: RoPalette.alpha(RoPalette.scrim, sniperWindow.colorPickerOnly ? 0.08 : 0.251)
        visible: !sniperWindow.hasSelection || sniperWindow.colorPickerOnly
    }

    // Dual-contrast crosshairs (dark outer casing + light inner hairline)
    // stay legible on both pure white and pure black wallpapers.
    Item {
        anchors.fill: parent
        visible: !sniperWindow.hasSelection || sniperWindow.colorPickerOnly
        Rectangle {
            x: 0
            y: mouseArea.mouseY - 1
            width: parent.width
            height: 3
            color: Qt.rgba(0, 0, 0, 0.55)
        }
        Rectangle {
            x: 0
            y: mouseArea.mouseY
            width: parent.width
            height: 1
            color: Qt.rgba(1, 1, 1, 0.92)
        }
        Rectangle {
            x: mouseArea.mouseX - 1
            y: 0
            width: 3
            height: parent.height
            color: Qt.rgba(0, 0, 0, 0.55)
        }
        Rectangle {
            x: mouseArea.mouseX
            y: 0
            width: 1
            height: parent.height
            color: Qt.rgba(1, 1, 1, 0.92)
        }
    }

    // Selection frame — high-contrast instrument edge, draggable body, and interactive corner handles.
    Rectangle {
        id: selectionBox
        z: 20
        visible: sniperWindow.hasSelection && !sniperWindow.colorPickerOnly
        x: sniperWindow.selX
        y: sniperWindow.selY
        width: sniperWindow.selW
        height: sniperWindow.selH
        color: "transparent"
        border.color: RoPalette.card
        border.width: 1.5

        Rectangle {
            anchors.fill: parent
            color: "transparent"
            border.color: sniperWindow.lockSquare ? RoPalette.success : (sniperWindow.lock16to9 ? RoPalette.warning : RoPalette.accent)
            border.width: 1
            anchors.margins: -1
        }

        // Drag inside selection to move it; double-click inside to confirm.
        MouseArea {
            id: moveSelectionArea
            anchors.fill: parent
            enabled: sniperWindow.hasSelection && !sniperWindow.isSelecting && !sniperWindow.colorPickerOnly
            hoverEnabled: true
            cursorShape: Qt.SizeAllCursor

            property real pressWinX: 0
            property real pressWinY: 0
            property real origX: 0
            property real origY: 0
            property real origW: 0
            property real origH: 0

            onPressed: mouse => {
                keyboardController.forceActiveFocus();
                const pt = mapToItem(frozenImage, mouse.x, mouse.y);
                pressWinX = pt.x;
                pressWinY = pt.y;
                origX = sniperWindow.selX;
                origY = sniperWindow.selY;
                origW = sniperWindow.selW;
                origH = sniperWindow.selH;
                sniperWindow.isAdjusting = true;
            }
            onPositionChanged: mouse => {
                if (!pressed)
                    return;
                const pt = mapToItem(frozenImage, mouse.x, mouse.y);
                const dx = pt.x - pressWinX;
                const dy = pt.y - pressWinY;
                const nextX = Math.max(0, Math.min(sniperWindow.width - origW, origX + dx));
                const nextY = Math.max(0, Math.min(sniperWindow.height - origH, origY + dy));
                sniperWindow.startX = nextX;
                sniperWindow.startY = nextY;
                sniperWindow.currentX = nextX + origW;
                sniperWindow.currentY = nextY + origH;
            }
            onReleased: {
                sniperWindow.isAdjusting = false;
                sniperWindow.recordValidSelection();
            }
            onDoubleClicked: {
                sniperWindow.isAdjusting = false;
                sniperWindow.confirmCapture("");
            }
        }

        // Interactive corner resize handles (0: TL, 1: TR, 2: BL, 3: BR).
        Repeater {
            model: 4
            Item {
                id: cornerHandle
                required property int index
                z: 25
                width: 18
                height: 18
                x: (index % 2 === 0 ? -9 : selectionBox.width - 9)
                y: (index < 2 ? -9 : selectionBox.height - 9)

                Rectangle {
                    anchors.centerIn: parent
                    width: 10
                    height: 10
                    radius: 3
                    color: handleMouse.containsMouse || handleMouse.pressed ? RoPalette.accent : RoPalette.card
                    border.color: RoPalette.accent
                    border.width: 1.5
                }

                MouseArea {
                    id: handleMouse
                    anchors.fill: parent
                    enabled: sniperWindow.hasSelection && !sniperWindow.isSelecting && !sniperWindow.colorPickerOnly
                    hoverEnabled: true
                    cursorShape: (cornerHandle.index === 0 || cornerHandle.index === 3) ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor

                    property real fixedX: 0
                    property real fixedY: 0

                    onPressed: {
                        keyboardController.forceActiveFocus();
                        fixedX = (cornerHandle.index % 2 === 0) ? (sniperWindow.selX + sniperWindow.selW) : sniperWindow.selX;
                        fixedY = (cornerHandle.index < 2) ? (sniperWindow.selY + sniperWindow.selH) : sniperWindow.selY;
                        sniperWindow.isAdjusting = true;
                    }
                    onPositionChanged: mouse => {
                        if (!pressed)
                            return;
                        const pt = mapToItem(frozenImage, mouse.x, mouse.y);
                        const px = Math.max(0, Math.min(sniperWindow.width, pt.x));
                        const py = Math.max(0, Math.min(sniperWindow.height, pt.y));
                        const nx = Math.min(fixedX, px);
                        const ny = Math.min(fixedY, py);
                        const nw = Math.max(4, Math.abs(px - fixedX));
                        const nh = Math.max(4, Math.abs(py - fixedY));
                        sniperWindow.startX = nx;
                        sniperWindow.startY = ny;
                        sniperWindow.currentX = Math.min(sniperWindow.width, nx + nw);
                        sniperWindow.currentY = Math.min(sniperWindow.height, ny + nh);
                    }
                    onReleased: {
                        sniperWindow.isAdjusting = false;
                        sniperWindow.recordValidSelection();
                    }
                }
            }
        }

        Rectangle {
            x: 0
            y: parent.y > 34 ? -30 : 6
            height: 24
            width: dimText.implicitWidth + 16
            color: RoPalette.card
            radius: 7
            border.color: RoPalette.border
            border.width: 1
            Text {
                id: dimText
                anchors.centerIn: parent
                text: "%1 × %2".arg(Math.round(sniperWindow.selW * sniperWindow.sourceScaleX)).arg(Math.round(sniperWindow.selH * sniperWindow.sourceScaleY))
                color: RoPalette.text
                font.pixelSize: 11
                font.bold: true
                font.family: "monospace"
            }
        }

        Rectangle {
            id: miniToolbar
            visible: !sniperWindow.colorPickerOnly && !sniperWindow.isSelecting && !sniperWindow.isAdjusting && sniperWindow.hasSelection && sniperWindow.selW > 0 && sniperWindow.selH > 0
            z: 30
            x: Math.max(8 - sniperWindow.selX, Math.min(sniperWindow.width - sniperWindow.selX - width - 8, parent.width - width))
            y: {
                const below = parent.height + 10;
                if (sniperWindow.selY + below + height <= sniperWindow.height - 8)
                    return below;
                const above = -height - 10;
                if (sniperWindow.selY + above >= 8)
                    return above;
                return Math.max(8 - sniperWindow.selY, Math.min(sniperWindow.height - sniperWindow.selY - height - 8, parent.height - height - 8));
            }
            height: 58
            width: toolRow.implicitWidth + 20
            color: RoPalette.card
            radius: 14
            border.color: RoPalette.controlBorder
            border.width: 1

            MouseArea {
                anchors.fill: parent
                preventStealing: true
            }

            RowLayout {
                id: toolRow
                anchors.centerIn: parent
                spacing: 7
                ColumnLayout {
                    spacing: 1
                    Layout.leftMargin: 4
                    Text { text: qsTr("Selection"); color: RoPalette.text; font.pixelSize: 11; font.weight: Font.DemiBold }
                    Text { text: dimText.text; color: RoPalette.textMuted; font.pixelSize: 10; font.family: "monospace" }
                }
                Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 30; color: RoPalette.border }
                Button {
                    id: copyAction
                    text: qsTr("Copy")
                    Accessible.name: qsTr("Copy selection to clipboard")
                    implicitWidth: 86
                    implicitHeight: 38
                    focusPolicy: Qt.StrongFocus
                    ToolTip.visible: hovered; ToolTip.text: qsTr("Copy image to clipboard"); ToolTip.delay: 350
                    onClicked: sniperWindow.confirmCapture("copy")
                    contentItem: RowLayout {
                        spacing: 6
                        Text { text: "▣"; color: RoPalette.accent; font.pixelSize: 14 }
                        Text { text: copyAction.text; color: RoPalette.text; font.pixelSize: 12; font.weight: Font.DemiBold }
                    }
                    background: Rectangle {
                        radius: 10
                        color: copyAction.hovered ? RoPalette.cardHover : RoPalette.cardStrong
                        border.color: copyAction.activeFocus ? RoPalette.accent : RoPalette.border
                        border.width: copyAction.activeFocus ? 2 : 1
                    }
                }
                Button {
                    id: saveAction
                    text: qsTr("Save")
                    Accessible.name: qsTr("Save selection to library")
                    implicitWidth: 88
                    implicitHeight: 38
                    focusPolicy: Qt.StrongFocus
                    ToolTip.visible: hovered; ToolTip.text: qsTr("Save image to library"); ToolTip.delay: 350
                    onClicked: sniperWindow.confirmCapture("save")
                    contentItem: RowLayout {
                        spacing: 6
                        Text { text: "↓"; color: RoPalette.selectionText; font.pixelSize: 15; font.weight: Font.DemiBold }
                        Text { text: saveAction.text; color: RoPalette.selectionText; font.pixelSize: 12; font.weight: Font.DemiBold }
                    }
                    background: Rectangle {
                        radius: 10
                        color: saveAction.hovered ? RoPalette.accentHover : RoPalette.accent
                        border.color: saveAction.activeFocus ? RoPalette.accentSoft : "transparent"
                        border.width: saveAction.activeFocus ? 2 : 0
                    }
                }
                Button {
                    id: gifAction
                    text: "GIF"
                    Accessible.name: qsTr("Record selection as GIF")
                    visible: screenRecorderEngine !== null
                    implicitWidth: 68
                    implicitHeight: 38
                    focusPolicy: Qt.StrongFocus
                    ToolTip.visible: hovered; ToolTip.text: qsTr("Record this region as a 5-second GIF"); ToolTip.delay: 350
                    onClicked: {
                        const reg = Qt.rect(
                            Math.round(sniperWindow.selX * sniperWindow.sourceScaleX),
                            Math.round(sniperWindow.selY * sniperWindow.sourceScaleY),
                            Math.round(sniperWindow.selW * sniperWindow.sourceScaleX),
                            Math.round(sniperWindow.selH * sniperWindow.sourceScaleY)
                        );
                        if (screenRecorderEngine.startRegionGif(reg, 5)) {
                            captureEngine.finishForRecording();
                        } else {
                            captureEngine.cancelCapture();
                        }
                    }
                    contentItem: RowLayout {
                        spacing: 5
                        Text { text: "◌"; color: RoPalette.accent; font.pixelSize: 15 }
                        Text {
                            text: gifAction.text
                            color: RoPalette.text
                            font.pixelSize: 11
                            font.bold: true
                        }
                    }
                    background: Rectangle {
                        radius: 10
                        color: gifAction.hovered ? RoPalette.cardHover : "transparent"
                        border.color: gifAction.activeFocus ? RoPalette.accent : RoPalette.border
                        border.width: gifAction.activeFocus ? 2 : 1
                    }
                }
                Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 30; color: RoPalette.border }
                Button {
                    id: cancelAction
                    text: "×"
                    Accessible.name: qsTr("Cancel selection")
                    implicitWidth: 34
                    implicitHeight: 38
                    focusPolicy: Qt.StrongFocus
                    ToolTip.visible: hovered; ToolTip.text: qsTr("Cancel selection (Esc)"); ToolTip.delay: 350
                    onClicked: captureEngine.cancelCapture()
                    contentItem: Text {
                        text: cancelAction.text
                        color: RoPalette.textMuted
                        font.pixelSize: 20
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle {
                        radius: 10
                        color: cancelAction.hovered ? RoPalette.cardHover : "transparent"
                        border.color: cancelAction.activeFocus ? RoPalette.danger : "transparent"
                        border.width: cancelAction.activeFocus ? 2 : 0
                    }
                }
            }
        }
    }

    // Loupe — active when magnifierEnabled or forced on in colorPickerOnly mode.
    Rectangle {
        z: 30
        id: magnifier
        visible: sniperWindow.loupeActive && !sniperWindow.hasSelection
        width: 136
        height: 136
        radius: 68
        color: RoPalette.card
        border.color: RoPalette.accent
        border.width: 2
        clip: true
        x: (mouseArea.mouseX + 20 + width > sniperWindow.width) ? mouseArea.mouseX - width - 20 : mouseArea.mouseX + 20
        y: (mouseArea.mouseY + 20 + height > sniperWindow.height) ? mouseArea.mouseY - height - 20 : mouseArea.mouseY + 20
        Item {
            anchors.fill: parent
            clip: true
            Image {
                source: frozenImage.source
                cache: false
                width: frozenImage.width * settingsManager.magnifierZoom
                height: frozenImage.height * settingsManager.magnifierZoom
                x: -(mouseArea.mouseX * settingsManager.magnifierZoom - parent.width / 2)
                y: -(mouseArea.mouseY * settingsManager.magnifierZoom - parent.height / 2)
            }
            // Dual-contrast loupe reticle
            Rectangle {
                anchors.centerIn: parent
                width: parent.width
                height: 3
                color: Qt.rgba(0, 0, 0, 0.45)
            }
            Rectangle {
                anchors.centerIn: parent
                width: parent.width
                height: 1
                color: Qt.rgba(1, 1, 1, 0.85)
            }
            Rectangle {
                anchors.centerIn: parent
                width: 3
                height: parent.height
                color: Qt.rgba(0, 0, 0, 0.45)
            }
            Rectangle {
                anchors.centerIn: parent
                width: 1
                height: parent.height
                color: Qt.rgba(1, 1, 1, 0.85)
            }
            Rectangle {
                anchors.bottom: parent.bottom
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottomMargin: 8
                height: 20
                width: Math.min(parent.width - 16, hexRow.implicitWidth + 12)
                radius: 5
                color: RoPalette.alpha(RoPalette.card, 0.92)
                RowLayout {
                    id: hexRow
                    anchors.centerIn: parent
                    spacing: 4
                    Rectangle {
                        visible: sniperWindow.sampledColor.length > 0
                        Layout.preferredWidth: 10
                        Layout.preferredHeight: 10
                        radius: 5
                        color: sniperWindow.sampledColor.length > 0 ? sniperWindow.sampledColor : "transparent"
                        border.color: RoPalette.border
                        border.width: 1
                    }
                    Text {
                        id: hexLabel
                        text: sniperWindow.sampledColor
                        color: RoPalette.text
                        font.pixelSize: 10
                        font.bold: true
                        font.family: "monospace"
                    }
                }
            }
        }
    }

    // Bottom hint pill
    Rectangle {
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottomMargin: 22
        height: 30
        width: hintRow.implicitWidth + 28
        radius: 15
        color: RoPalette.alpha(RoPalette.card, 0.878)
        border.color: RoPalette.border
        border.width: 1
        visible: !sniperWindow.hasSelection || sniperWindow.colorPickerOnly
        RowLayout {
            id: hintRow
            anchors.centerIn: parent
            spacing: 12
            Text {
                text: sniperWindow.colorPickerOnly
                    ? qsTr("Click to copy color  ·  Esc cancel")
                    : qsTr("Drag to select  ·  Enter confirm  ·  C copy color  ·  Esc cancel")
                color: RoPalette.textMuted
                font.pixelSize: 11
            }
        }
    }

    Rectangle {
        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.topMargin: 20
        height: 32
        width: modeRow.implicitWidth + 24
        radius: 16
        color: RoPalette.alpha(RoPalette.card, 0.878)
        border.color: RoPalette.border
        border.width: 1
        RowLayout {
            id: modeRow
            anchors.centerIn: parent
            spacing: 8
            Rectangle {
                Layout.preferredWidth: 7
                Layout.preferredHeight: 7
                radius: 4
                color: sniperWindow.colorPickerOnly
                    ? RoPalette.accent
                    : (sniperWindow.lockSquare ? RoPalette.success : (sniperWindow.lock16to9 ? RoPalette.warning : RoPalette.accent))
            }
            Text {
                text: sniperWindow.colorPickerOnly
                    ? qsTr("Color picker")
                    : (sniperWindow.lockSquare ? qsTr("Square selection") : (sniperWindow.lock16to9 ? qsTr("16:9 selection") : qsTr("Precision selection")))
                color: RoPalette.text
                font.pixelSize: 11
                font.weight: Font.DemiBold
            }
            Text {
                text: qsTr("Esc to cancel")
                color: RoPalette.textMuted
                font.pixelSize: 10
            }
        }
    }

    MouseArea {
        id: mouseArea
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.CrossCursor

        property real pressX: 0
        property real pressY: 0
        property bool pendingNewSelection: false

        onPressed: mouse => {
            keyboardController.forceActiveFocus();
            if (sniperWindow.colorPickerOnly) {
                sniperWindow.pickColorAt(mouse.x, mouse.y);
                return;
            }
            if (sniperWindow.hasSelection && sniperWindow.selW > 2 && sniperWindow.selH > 2) {
                sniperWindow.recordValidSelection();
            }
            pressX = mouse.x;
            pressY = mouse.y;
            pendingNewSelection = true;
        }
        onPositionChanged: mouse => {
            if (sniperWindow.colorPickerOnly)
                return;
            if (pendingNewSelection && (Math.abs(mouse.x - pressX) >= 4 || Math.abs(mouse.y - pressY) >= 4)) {
                pendingNewSelection = false;
                sniperWindow.startX = pressX;
                sniperWindow.startY = pressY;
                sniperWindow.currentX = mouse.x;
                sniperWindow.currentY = mouse.y;
                sniperWindow.isSelecting = true;
                sniperWindow.hasSelection = true;
            } else if (sniperWindow.isSelecting) {
                sniperWindow.currentX = mouse.x;
                sniperWindow.currentY = mouse.y;
            }
        }
        onReleased: mouse => {
            if (sniperWindow.colorPickerOnly)
                return;
            if (sniperWindow.isSelecting) {
                sniperWindow.currentX = mouse.x;
                sniperWindow.currentY = mouse.y;
                // Bake constrained geometry before releasing isSelecting so Shift/Ctrl release
                // does not distort the completed selection and Shift+Arrow stays decoupled.
                const finalX = sniperWindow.selX;
                const finalY = sniperWindow.selY;
                const finalW = sniperWindow.selW;
                const finalH = sniperWindow.selH;
                sniperWindow.startX = finalX;
                sniperWindow.startY = finalY;
                sniperWindow.currentX = finalX + finalW;
                sniperWindow.currentY = finalY + finalH;
                sniperWindow.isSelecting = false;
                if (finalW < 4 && finalH < 4) {
                    sniperWindow.hasSelection = false;
                } else {
                    sniperWindow.recordValidSelection();
                }
            } else if (pendingNewSelection) {
                pendingNewSelection = false;
                sniperWindow.hasSelection = false;
            }
        }
        onDoubleClicked: {
            if (sniperWindow.colorPickerOnly)
                return;
            pendingNewSelection = false;
            sniperWindow.isSelecting = false;
            if (sniperWindow.hasSelection && sniperWindow.selW > 2 && sniperWindow.selH > 2) {
                sniperWindow.confirmCapture("");
                return;
            }
            if (sniperWindow.lastValidSelection && (Date.now() - sniperWindow.lastValidSelection.timestamp) < 800) {
                const prev = sniperWindow.lastValidSelection;
                sniperWindow.startX = prev.startX;
                sniperWindow.startY = prev.startY;
                sniperWindow.currentX = prev.currentX;
                sniperWindow.currentY = prev.currentY;
                sniperWindow.hasSelection = true;
                sniperWindow.confirmCapture("");
            }
        }
    }
}
