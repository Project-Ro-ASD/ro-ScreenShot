import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: snackbarRoot
    RoMotion { id: motion }

    property var colors: RoPalette
    property var messageQueue: []
    property bool isShowing: false
    property string currentText: ""
    property string currentType: "info" // "success", "error", "warning", "info"
    property string currentActionText: ""
    property var currentActionCallback: null

    implicitWidth: 380
    implicitHeight: 48
    anchors.horizontalCenter: parent ? parent.horizontalCenter : undefined
    anchors.bottom: parent ? parent.bottom : undefined
    anchors.bottomMargin: 24
    visible: bg.opacity > 0
    z: 9999

    function showMessage(text, type, actionText, actionCallback) {
        var item = {
            text: text,
            type: type || "info",
            actionText: actionText || "",
            actionCallback: actionCallback || null
        }
        messageQueue.push(item)
        if (!isShowing) {
            processNextMessage()
        }
    }

    function processNextMessage() {
        if (messageQueue.length === 0) {
            isShowing = false
            return
        }
        var next = messageQueue.shift()
        currentText = next.text
        currentType = next.type
        currentActionText = next.actionText
        currentActionCallback = next.actionCallback
        isShowing = true
        dismissTimer.restart()
    }

    function dismiss() {
        isShowing = false
        dismissTimer.stop()
        queueTimer.restart()
    }

    Timer {
        id: dismissTimer
        interval: currentActionText.length > 0 ? 5500 : 3500
        repeat: false
        onTriggered: snackbarRoot.dismiss()
    }

    Timer {
        id: queueTimer
        interval: 200
        repeat: false
        onTriggered: snackbarRoot.processNextMessage()
    }

    Rectangle {
        id: bg
        anchors.fill: parent
        radius: RoTokens.radiusSm
        color: (snackbarRoot.colors && snackbarRoot.colors.cardStrong) ? snackbarRoot.colors.cardStrong : RoPalette.card
        border.color: {
            if (currentType === "success") return (snackbarRoot.colors && snackbarRoot.colors.success) ? snackbarRoot.colors.success : RoPalette.success
            if (currentType === "error") return (snackbarRoot.colors && snackbarRoot.colors.danger) ? snackbarRoot.colors.danger : RoPalette.danger
            if (currentType === "warning") return (snackbarRoot.colors && snackbarRoot.colors.warning) ? snackbarRoot.colors.warning : RoPalette.warning
            return (snackbarRoot.colors && snackbarRoot.colors.accentB) ? snackbarRoot.colors.accentB : RoPalette.accent
        }
        border.width: 1.5
        opacity: snackbarRoot.isShowing ? 1.0 : 0.0
        transform: Translate {
            y: snackbarRoot.isShowing ? 0 : 20
            Behavior on y { NumberAnimation { duration: motion.standard; easing.type: Easing.OutCubic } }
        }

        Behavior on opacity { NumberAnimation { duration: motion.standard } }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 10
            spacing: 12

            Text {
                text: snackbarRoot.currentText
                color: (snackbarRoot.colors && snackbarRoot.colors.text) ? snackbarRoot.colors.text : RoPalette.text
                font.pixelSize: 13
                font.bold: true
                elide: Text.ElideRight
                Layout.fillWidth: true
            }

            // Optional action button (e.g. Undo)
            Button {
                id: actionBtn
                visible: snackbarRoot.currentActionText.length > 0
                text: snackbarRoot.currentActionText
                hoverEnabled: true
                focusPolicy: Qt.StrongFocus
                Accessible.name: snackbarRoot.currentActionText
                onClicked: {
                    if (snackbarRoot.currentActionCallback) {
                        snackbarRoot.currentActionCallback()
                    }
                    snackbarRoot.dismiss()
                }
                contentItem: Text {
                    id: actionLabel
                    text: actionBtn.text
                    color: (snackbarRoot.colors && snackbarRoot.colors.accent) ? snackbarRoot.colors.accent : RoPalette.accent
                    font.pixelSize: 12
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    implicitWidth: Math.max(60, actionLabel.implicitWidth + 16)
                    implicitHeight: 28
                    color: actionBtn.hovered
                           ? ((snackbarRoot.colors && snackbarRoot.colors.accentSoft) ? snackbarRoot.colors.accentSoft : RoPalette.accentSoft)
                           : "transparent"
                    border.color: actionBtn.activeFocus
                                  ? ((snackbarRoot.colors && snackbarRoot.colors.accent) ? snackbarRoot.colors.accent : RoPalette.accent)
                                  : "transparent"
                    border.width: actionBtn.activeFocus ? RoTokens.focusRingWidth : 0
                    radius: RoTokens.radiusXs
                }
            }

            // Close button
            Button {
                id: closeBtn
                flat: true
                hoverEnabled: true
                focusPolicy: Qt.StrongFocus
                Accessible.name: qsTr("Dismiss notification")
                onClicked: snackbarRoot.dismiss()
                contentItem: Text {
                    text: "✕"
                    color: (snackbarRoot.colors && snackbarRoot.colors.textSoft) ? snackbarRoot.colors.textSoft : RoPalette.textMuted
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    implicitWidth: 24
                    implicitHeight: 24
                    radius: RoTokens.radiusXs
                    color: closeBtn.hovered
                           ? ((snackbarRoot.colors && snackbarRoot.colors.cardHover) ? snackbarRoot.colors.cardHover : RoPalette.cardHover)
                           : "transparent"
                    border.color: closeBtn.activeFocus
                                  ? ((snackbarRoot.colors && snackbarRoot.colors.accent) ? snackbarRoot.colors.accent : RoPalette.accent)
                                  : "transparent"
                    border.width: closeBtn.activeFocus ? RoTokens.focusRingWidth : 0
                }
            }
        }
    }
}
