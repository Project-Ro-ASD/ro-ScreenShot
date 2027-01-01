import "components"
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window

Window {
    id: hudWindow
    title: qsTr("ro-ScreenShot Recording HUD")
    flags: Qt.WindowStaysOnTopHint | Qt.FramelessWindowHint | Qt.Tool
    color: "transparent"
    visible: screenRecorderEngine ? screenRecorderEngine.isRecording : false
    width: 348
    height: 62

    // Default position at bottom center of available desktop work area
    x: Screen.virtualX + Math.round((Screen.desktopAvailableWidth - width) / 2)
    y: Screen.virtualY + Screen.desktopAvailableHeight - height - 48

    Rectangle {
        id: hudCard
        anchors.fill: parent
        radius: RoTokens.radiusLg
        color: RoPalette.card
        border.color: RoPalette.border
        border.width: 1

        // Drag area for movable HUD
        MouseArea {
            id: dragArea
            anchors.fill: parent
            cursorShape: Qt.SizeAllCursor
            onPressed: hudWindow.startSystemMove()
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 16
            spacing: 12

            // Recording Pulsing Dot
            Rectangle {
                id: recordingDot
                Layout.preferredWidth: 12
                Layout.preferredHeight: 12
                radius: 6
                color: RoPalette.danger
                readonly property bool isPulsing: RoMotionScale.factor > 0 && screenRecorderEngine !== null && screenRecorderEngine.isRecording && !screenRecorderEngine.isPaused
                onIsPulsingChanged: if (!isPulsing) opacity = 1.0
                SequentialAnimation on opacity {
                    loops: Animation.Infinite
                    running: recordingDot.isPulsing
                    NumberAnimation {
                        from: 1.0
                        to: 0.3
                        duration: 600
                        easing.type: Easing.InOutQuad
                    }
                    NumberAnimation {
                        from: 0.3
                        to: 1.0
                        duration: 600
                        easing.type: Easing.InOutQuad
                    }
                }
            }

            // Duration Label
            Text {
                text: screenRecorderEngine ? screenRecorderEngine.formattedDuration : "00:00"
                color: RoPalette.text
                font.pixelSize: 15
                font.bold: true
                font.family: "monospace"
                Layout.alignment: Qt.AlignVCenter
            }

            // Live VU Meter Bar
            Rectangle {
                Layout.preferredWidth: 36
                Layout.preferredHeight: 8
                radius: 4
                color: RoPalette.cardHover
                Layout.alignment: Qt.AlignVCenter

                Rectangle {
                    height: parent.height
                    radius: 4
                    width: parent.width * Math.max(0.0, Math.min(1.0, screenRecorderEngine ? screenRecorderEngine.audioLevel : 0.0))
                    color: width > 26 ? RoPalette.danger : (width > 16 ? RoPalette.warning : RoPalette.success)
                    Behavior on width {
                        NumberAnimation {
                            duration: 80
                        }
                    }
                }
            }

            Item {
                Layout.fillWidth: true
            }

            // Mic Toggle (monochrome vector glyph matching theme color)
            Button {
                id: micBtn
                readonly property bool micOn: Boolean(screenRecorderEngine && screenRecorderEngine.micEnabled)
                readonly property color glyphColor: micOn ? RoPalette.selectionText : RoPalette.text
                flat: true
                hoverEnabled: true
                focusPolicy: Qt.StrongFocus
                Layout.preferredWidth: 32
                Layout.preferredHeight: 32
                Accessible.name: micOn ? qsTr("Mute microphone") : qsTr("Unmute microphone")
                ToolTip.visible: hovered
                ToolTip.text: Accessible.name
                ToolTip.delay: 350
                background: Rectangle {
                    radius: 16
                    color: micBtn.micOn
                           ? (micBtn.hovered ? RoPalette.accentHover : RoPalette.accent)
                           : (micBtn.hovered ? RoPalette.cardStrong : RoPalette.cardHover)
                    border.color: micBtn.activeFocus ? (micBtn.micOn ? RoPalette.text : RoPalette.accent) : "transparent"
                    border.width: micBtn.activeFocus ? RoTokens.focusRingWidth : 0
                }
                contentItem: Item {
                    Canvas {
                        id: micCanvas
                        anchors.centerIn: parent
                        width: 16
                        height: 16
                        property color strokeColor: micBtn.glyphColor
                        property bool muted: !micBtn.micOn
                        onStrokeColorChanged: requestPaint()
                        onMutedChanged: requestPaint()
                        onPaint: {
                            var ctx = getContext("2d");
                            ctx.clearRect(0, 0, width, height);
                            ctx.strokeStyle = strokeColor;
                            ctx.fillStyle = strokeColor;
                            ctx.lineWidth = 1.6;
                            ctx.lineCap = "round";
                            ctx.lineJoin = "round";

                            // Capsule
                            ctx.beginPath();
                            ctx.roundedRect(5.5, 2, 5, 7.5, 2.5, 2.5);
                            ctx.fill();

                            // Cradle arc
                            ctx.beginPath();
                            ctx.arc(8, 7.5, 4.5, 0.15 * Math.PI, 0.85 * Math.PI, false);
                            ctx.stroke();

                            // Stem and base
                            ctx.beginPath();
                            ctx.moveTo(8, 12);
                            ctx.lineTo(8, 14.5);
                            ctx.moveTo(5.5, 14.5);
                            ctx.lineTo(10.5, 14.5);
                            ctx.stroke();

                            // Mute slash
                            if (muted) {
                                ctx.beginPath();
                                ctx.moveTo(2.5, 2.5);
                                ctx.lineTo(13.5, 13.5);
                                ctx.stroke();
                            }
                        }
                    }
                }
                onClicked: {
                    if (screenRecorderEngine) {
                        screenRecorderEngine.micEnabled = !screenRecorderEngine.micEnabled;
                    }
                }
            }

            // Pause / Resume Button (monochrome vector glyph matching theme color)
            Button {
                id: pauseBtn
                readonly property bool paused: Boolean(screenRecorderEngine && screenRecorderEngine.isPaused)
                flat: true
                hoverEnabled: true
                focusPolicy: Qt.StrongFocus
                Layout.preferredWidth: 32
                Layout.preferredHeight: 32
                Accessible.name: paused ? qsTr("Resume recording") : qsTr("Pause recording")
                ToolTip.visible: hovered
                ToolTip.text: Accessible.name
                ToolTip.delay: 350
                background: Rectangle {
                    radius: 16
                    color: pauseBtn.hovered ? RoPalette.cardStrong : RoPalette.cardHover
                    border.color: pauseBtn.activeFocus ? RoPalette.accent : "transparent"
                    border.width: pauseBtn.activeFocus ? RoTokens.focusRingWidth : 0
                }
                contentItem: Item {
                    // Pause bars
                    Row {
                        visible: !pauseBtn.paused
                        anchors.centerIn: parent
                        spacing: 3
                        Rectangle { width: 3; height: 11; radius: 1; color: RoPalette.text }
                        Rectangle { width: 3; height: 11; radius: 1; color: RoPalette.text }
                    }
                    // Resume play triangle
                    Canvas {
                        visible: pauseBtn.paused
                        anchors.centerIn: parent
                        width: 12
                        height: 12
                        property color fillCol: RoPalette.text
                        onFillColChanged: requestPaint()
                        onPaint: {
                            var ctx = getContext("2d");
                            ctx.clearRect(0, 0, width, height);
                            ctx.fillStyle = fillCol;
                            ctx.beginPath();
                            ctx.moveTo(2.5, 1.5);
                            ctx.lineTo(10.5, 6);
                            ctx.lineTo(2.5, 10.5);
                            ctx.closePath();
                            ctx.fill();
                        }
                    }
                }
                onClicked: {
                    if (screenRecorderEngine) {
                        if (screenRecorderEngine.isPaused) {
                            screenRecorderEngine.resumeRecording();
                        } else {
                            screenRecorderEngine.pauseRecording();
                        }
                    }
                }
            }

            // Stop Recording Button (monochrome square glyph)
            Button {
                id: stopBtn
                flat: true
                hoverEnabled: true
                focusPolicy: Qt.StrongFocus
                Layout.preferredWidth: 32
                Layout.preferredHeight: 32
                Accessible.name: qsTr("Stop recording")
                ToolTip.visible: hovered
                ToolTip.text: Accessible.name
                ToolTip.delay: 350
                background: Rectangle {
                    radius: 16
                    color: stopBtn.hovered ? (RoPalette.darkMode ? Qt.lighter(RoPalette.danger, 1.1) : Qt.darker(RoPalette.danger, 1.12)) : RoPalette.danger
                    border.color: stopBtn.activeFocus ? RoPalette.text : "transparent"
                    border.width: stopBtn.activeFocus ? RoTokens.focusRingWidth : 0
                }
                contentItem: Item {
                    Rectangle {
                        anchors.centerIn: parent
                        width: 10
                        height: 10
                        radius: 2
                        color: RoPalette.dangerText
                    }
                }
                onClicked: {
                    if (screenRecorderEngine) {
                        screenRecorderEngine.stopRecording();
                    }
                }
            }
        }
    }
}
