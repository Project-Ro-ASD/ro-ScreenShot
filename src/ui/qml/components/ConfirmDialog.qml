import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: dialogRoot
    RoMotion { id: motion }

    property string title: qsTr("Onay")
    property string message: ""
    property string confirmText: qsTr("Onayla")
    property string cancelText: qsTr("İptal")
    property bool isDestructive: false
    property var colors: RoPalette

    signal accepted
    signal rejected

    anchors.fill: parent
    visible: opacity > 0.0
    opacity: 0.0

    onVisibleChanged: {
        if (visible)
            confirmBtn.forceActiveFocus();
    }

    Behavior on opacity {
        NumberAnimation {
            duration: motion.standard
            easing.type: Easing.OutCubic
        }
    }

    property var _pendingConfirm: null

    function open(dialogTitle, dialogMessage, destructive, onConfirm) {
        if (dialogTitle !== undefined)
            title = dialogTitle;
        if (dialogMessage !== undefined)
            message = dialogMessage;
        if (destructive !== undefined)
            isDestructive = destructive;
        _pendingConfirm = onConfirm || null;
        opacity = 1.0;
    }

    function close() {
        _pendingConfirm = null;
        opacity = 0.0;
    }

    onAccepted: {
        var cb = _pendingConfirm;
        _pendingConfirm = null;
        if (cb)
            cb();
    }

    // Modal background dimmer
    Rectangle {
        anchors.fill: parent
        color: RoPalette.scrim
        opacity: 0.65

        MouseArea {
            anchors.fill: parent
            onClicked: {
                dialogRoot.rejected();
                dialogRoot.close();
            }
        }
    }

    // Dialog card
    Rectangle {
        id: card
        scale: dialogRoot.opacity > 0 ? 1.0 : motion.dialogHiddenScale
        width: Math.min(dialogRoot.width - 40, 420)
        implicitHeight: contentCol.implicitHeight + 40
        anchors.centerIn: parent
        radius: RoTokens.radiusLg
        color: (dialogRoot.colors && dialogRoot.colors.card) ? dialogRoot.colors.card : RoPalette.card
        border.color: (dialogRoot.colors && dialogRoot.colors.border) ? dialogRoot.colors.border : RoPalette.border
        border.width: 1
        Behavior on scale { NumberAnimation { duration: motion.standard; easing.type: Easing.OutBack } }

        MouseArea {
            anchors.fill: parent
            preventStealing: true
        }

        ColumnLayout {
            id: contentCol
            anchors.fill: parent
            anchors.margins: 20
            spacing: 16

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                Rectangle {
                    Layout.preferredWidth: 32
                    Layout.preferredHeight: 32
                    radius: 10
                    color: dialogRoot.isDestructive ? RoPalette.dangerSoft : (dialogRoot.colors ? dialogRoot.colors.accentSoft : RoPalette.accentSoft)

                    Text {
                        anchors.centerIn: parent
                        text: dialogRoot.isDestructive ? "!" : "i"
                        color: dialogRoot.isDestructive
                               ? (RoPalette.darkMode ? RoPalette.danger : Qt.darker(RoPalette.danger, 1.25))
                               : (dialogRoot.colors ? dialogRoot.colors.accent : RoPalette.accent)
                        font.pixelSize: 16
                        font.bold: true
                    }
                }

                Text {
                    text: dialogRoot.title
                    color: (dialogRoot.colors && dialogRoot.colors.text) ? dialogRoot.colors.text : RoPalette.text
                    font.pixelSize: 16
                    font.bold: true
                    Layout.fillWidth: true
                }
            }

            Text {
                text: dialogRoot.message
                color: (dialogRoot.colors && dialogRoot.colors.textMuted) ? dialogRoot.colors.textMuted : RoPalette.textMuted
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            Item {
                Layout.preferredHeight: 4
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Item {
                    Layout.fillWidth: true
                }

                Button {
                    id: cancelBtn
                    text: dialogRoot.cancelText
                    hoverEnabled: true
                    focusPolicy: Qt.StrongFocus
                    Accessible.name: dialogRoot.cancelText
                    KeyNavigation.tab: confirmBtn
                    KeyNavigation.backtab: confirmBtn
                    Keys.onReturnPressed: function(event) {
                        event.accepted = true;
                        dialogRoot.rejected();
                        dialogRoot.close();
                    }
                    Keys.onEnterPressed: function(event) {
                        event.accepted = true;
                        dialogRoot.rejected();
                        dialogRoot.close();
                    }
                    onClicked: {
                        dialogRoot.rejected();
                        dialogRoot.close();
                    }
                    contentItem: Text {
                        text: cancelBtn.text
                        color: (dialogRoot.colors && dialogRoot.colors.textSoft) ? dialogRoot.colors.textSoft : RoPalette.textMuted
                        font.pixelSize: 13
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle {
                        implicitWidth: 90
                        implicitHeight: 36
                        color: cancelBtn.hovered ? (dialogRoot.colors ? dialogRoot.colors.cardHover : RoPalette.cardHover) : "transparent"
                        border.color: cancelBtn.activeFocus
                                      ? ((dialogRoot.colors && dialogRoot.colors.accent) ? dialogRoot.colors.accent : RoPalette.accent)
                                      : ((dialogRoot.colors && dialogRoot.colors.border) ? dialogRoot.colors.border : RoPalette.border)
                        border.width: cancelBtn.activeFocus ? RoTokens.focusRingWidth : 1
                        radius: 9
                    }
                }

                Button {
                    id: confirmBtn
                    text: dialogRoot.confirmText
                    hoverEnabled: true
                    focusPolicy: Qt.StrongFocus
                    Accessible.name: dialogRoot.confirmText
                    KeyNavigation.tab: cancelBtn
                    KeyNavigation.backtab: cancelBtn
                    Keys.onReturnPressed: function(event) {
                        event.accepted = true;
                        dialogRoot.accepted();
                        dialogRoot.close();
                    }
                    Keys.onEnterPressed: function(event) {
                        event.accepted = true;
                        dialogRoot.accepted();
                        dialogRoot.close();
                    }
                    onClicked: {
                        dialogRoot.accepted();
                        dialogRoot.close();
                    }
                    contentItem: Text {
                        text: confirmBtn.text
                        color: dialogRoot.isDestructive ? RoPalette.dangerText : RoPalette.selectionText
                        font.pixelSize: 13
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle {
                        implicitWidth: 110
                        implicitHeight: 36
                        color: dialogRoot.isDestructive ? (confirmBtn.hovered ? (RoPalette.darkMode ? Qt.lighter(RoPalette.danger, 1.10) : Qt.darker(RoPalette.danger, 1.12)) : RoPalette.danger) : (confirmBtn.hovered ? RoPalette.accentHover : RoPalette.accent)
                        border.width: confirmBtn.activeFocus ? RoTokens.focusRingWidth : 0
                        border.color: dialogRoot.isDestructive ? RoPalette.dangerText : RoPalette.selectionText
                        radius: 9

                        Rectangle {
                            visible: confirmBtn.activeFocus
                            anchors.fill: parent
                            anchors.margins: -3
                            radius: 12
                            color: "transparent"
                            border.width: RoTokens.focusRingWidth
                            border.color: (dialogRoot.colors && dialogRoot.colors.text) ? dialogRoot.colors.text : RoPalette.text
                        }
                    }
                }
            }
        }
    }

    Keys.onEscapePressed: function(event) {
        event.accepted = true;
        dialogRoot.rejected();
        dialogRoot.close();
    }
    Keys.onTabPressed: function(event) {
        event.accepted = true;
        if (confirmBtn.activeFocus)
            cancelBtn.forceActiveFocus();
        else
            confirmBtn.forceActiveFocus();
    }
    Keys.onBacktabPressed: function(event) {
        event.accepted = true;
        if (cancelBtn.activeFocus)
            confirmBtn.forceActiveFocus();
        else
            cancelBtn.forceActiveFocus();
    }
    Keys.onReturnPressed: function(event) {
        event.accepted = true;
        if (cancelBtn.activeFocus) {
            dialogRoot.rejected();
        } else {
            dialogRoot.accepted();
        }
        dialogRoot.close();
    }
    Keys.onEnterPressed: function(event) {
        event.accepted = true;
        if (cancelBtn.activeFocus) {
            dialogRoot.rejected();
        } else {
            dialogRoot.accepted();
        }
        dialogRoot.close();
    }
}
