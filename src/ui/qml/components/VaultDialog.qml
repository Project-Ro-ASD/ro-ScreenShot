import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

RoDialog {
    id: vaultDialog
    title: qsTr("Encrypted Privacy Vault (AES-256)")
    modal: true
    width: 660
    height: 540
    anchors.centerIn: Overlay.overlay

    readonly property bool hasVaultManager: typeof vaultManager !== "undefined" && vaultManager !== null
    property bool isUnlocked: hasVaultManager ? vaultManager.isUnlocked : false
    property string statusText: ""
    property bool statusIsError: false
    property string pendingImagePath: ""
    property var vaultItems: []
    property bool showChangePassword: false
    property string pendingDeletePath: ""
    property string _exportTargetVaultPath: ""

    signal unlockRequested(string password)
    signal lockRequested()
    signal vaultMessage(string message, bool isError)

    function fileUrlToLocalPath(fileUrl) {
        var p = decodeURIComponent(fileUrl.toString());
        if (p.startsWith("file://"))
            p = p.substring(7);
        return p;
    }

    function encodeFolderUrl(dirPath) {
        if (!dirPath || dirPath.length === 0)
            return "";
        return "file://" + encodeURI(dirPath).replace(/#/g, "%23").replace(/\?/g, "%3F");
    }

    function formatBytes(bytes) {
        var b = Number(bytes || 0);
        if (b < 1024)
            return b + " B";
        if (b < 1024 * 1024)
            return (b / 1024).toFixed(1) + " KB";
        return (b / (1024 * 1024)).toFixed(2) + " MB";
    }

    function setStatus(msg, isErr) {
        statusText = msg || "";
        statusIsError = Boolean(isErr);
        if (msg && msg.length > 0)
            vaultMessage(msg, Boolean(isErr));
    }

    function clearPasswords() {
        passField.text = "";
        oldPassField.text = "";
        newPassField.text = "";
        confirmPassField.text = "";
    }

    function refreshItems() {
        if (!hasVaultManager || !isUnlocked) {
            vaultItems = [];
            return;
        }
        var items = vaultManager.listVaultItemsVariant();
        vaultItems = items ? items : [];
    }

    function attemptUnlock() {
        var pw = passField.text;
        if (!pw || pw.length === 0) {
            setStatus(qsTr("Please enter your vault password."), true);
            return;
        }
        statusText = "";
        statusIsError = false;
        if (hasVaultManager) {
            const ok = vaultManager.unlock(pw);
            passField.text = "";
            if (ok) {
                isUnlocked = true;
                refreshItems();
                setStatus(qsTr("Vault unlocked."), false);
            } else if (statusText.length === 0) {
                setStatus(qsTr("Failed to unlock vault."), true);
            }
        }
        vaultDialog.unlockRequested(pw);
    }

    function attemptLock() {
        clearPasswords();
        showChangePassword = false;
        pendingDeletePath = "";
        if (hasVaultManager) {
            vaultManager.lock();
        }
        isUnlocked = false;
        vaultItems = [];
        setStatus(qsTr("Vault locked."), false);
        vaultDialog.lockRequested();
    }

    function addImageToVault(localPath) {
        if (!hasVaultManager || !isUnlocked || !localPath || localPath.length === 0)
            return;
        if (vaultManager.encryptAndStoreImage(localPath)) {
            refreshItems();
            setStatus(qsTr("Image encrypted and added to vault."), false);
        } else if (statusText.length === 0) {
            setStatus(qsTr("Failed to encrypt image."), true);
        }
    }

    function attemptChangePassword() {
        if (!hasVaultManager || !isUnlocked)
            return;
        if (oldPassField.text.length === 0) {
            setStatus(qsTr("Enter your current password."), true);
            return;
        }
        if (newPassField.text.length < 8) {
            setStatus(qsTr("New password must be at least 8 characters."), true);
            return;
        }
        if (newPassField.text !== confirmPassField.text) {
            setStatus(qsTr("New passwords do not match."), true);
            return;
        }
        var ok = vaultManager.changePassword(oldPassField.text, newPassField.text);
        oldPassField.text = "";
        newPassField.text = "";
        confirmPassField.text = "";
        if (ok) {
            showChangePassword = false;
            setStatus(qsTr("Vault password updated."), false);
        } else if (statusText.length === 0) {
            setStatus(qsTr("Failed to change password."), true);
        }
    }

    Connections {
        target: vaultDialog.hasVaultManager ? vaultManager : null
        function onUnlockStateChanged(unlocked) {
            vaultDialog.isUnlocked = unlocked;
            if (unlocked) {
                vaultDialog.refreshItems();
            } else {
                vaultDialog.clearPasswords();
                vaultDialog.showChangePassword = false;
                vaultDialog.pendingDeletePath = "";
                vaultDialog.vaultItems = [];
            }
        }
        function onVaultChanged() {
            if (vaultDialog.isUnlocked)
                vaultDialog.refreshItems();
        }
        function onVaultError(message) {
            vaultDialog.setStatus(message, true);
        }
    }

    onOpened: {
        statusText = "";
        statusIsError = false;
        showChangePassword = false;
        pendingDeletePath = "";
        if (hasVaultManager)
            isUnlocked = vaultManager.isUnlocked;
        if (isUnlocked) {
            refreshItems();
        } else {
            passField.forceActiveFocus();
        }
    }

    onClosed: {
        clearPasswords();
        showChangePassword = false;
        pendingDeletePath = "";
    }

    onIsUnlockedChanged: {
        if (!isUnlocked) {
            clearPasswords();
            showChangePassword = false;
            pendingDeletePath = "";
            vaultItems = [];
        } else {
            refreshItems();
        }
    }

    FileDialog {
        id: addFileDialog
        title: qsTr("Select image to encrypt into vault")
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("Images (*.png *.jpg *.jpeg *.webp)"), qsTr("All files (*)")]
        currentFolder: (typeof settingsManager !== "undefined" && settingsManager && settingsManager.saveDirectory)
                       ? vaultDialog.encodeFolderUrl(settingsManager.saveDirectory) : ""
        onAccepted: {
            var localPath = vaultDialog.fileUrlToLocalPath(selectedFile);
            vaultDialog.addImageToVault(localPath);
        }
    }

    FileDialog {
        id: exportFileDialog
        title: qsTr("Export decrypted image")
        fileMode: FileDialog.SaveFile
        nameFilters: [qsTr("PNG Image (*.png)"), qsTr("JPEG Image (*.jpg *.jpeg)"), qsTr("WebP Image (*.webp)"), qsTr("All files (*)")]
        currentFolder: (typeof settingsManager !== "undefined" && settingsManager && settingsManager.saveDirectory)
                       ? vaultDialog.encodeFolderUrl(settingsManager.saveDirectory) : ""
        onAccepted: {
            if (!vaultDialog.hasVaultManager || vaultDialog._exportTargetVaultPath.length === 0)
                return;
            var destPath = vaultDialog.fileUrlToLocalPath(selectedFile);
            if (vaultManager.exportDecryptedImage(vaultDialog._exportTargetVaultPath, destPath)) {
                vaultDialog.setStatus(qsTr("Decrypted image exported."), false);
            } else {
                vaultDialog.setStatus(qsTr("Failed to export decrypted image."), true);
            }
            vaultDialog._exportTargetVaultPath = "";
        }
    }

    header: Rectangle {
        height: 52
        color: vaultDialog.shellColor
        radius: vaultDialog.surfaceRadius

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 18
            anchors.rightMargin: 18
            spacing: 10

            Text {
                text: qsTr("Encrypted Privacy Vault (AES-256)")
                color: vaultDialog.textColor
                font.pixelSize: 15
                font.bold: true
                Layout.fillWidth: true
            }

            Rectangle {
                implicitWidth: stateLabel.implicitWidth + 16
                implicitHeight: 24
                radius: 12
                color: vaultDialog.isUnlocked ? RoPalette.alpha(RoPalette.success, 0.16) : RoPalette.cardHover
                border.color: vaultDialog.isUnlocked ? RoPalette.success : vaultDialog.borderColor
                border.width: 1
                Text {
                    id: stateLabel
                    anchors.centerIn: parent
                    text: vaultDialog.isUnlocked ? qsTr("Unlocked · %1").arg(vaultDialog.vaultItems.length) : qsTr("Locked")
                    color: vaultDialog.isUnlocked ? RoPalette.success : vaultDialog.mutedTextColor
                    font.pixelSize: 11
                    font.bold: true
                }
            }
        }
    }

    contentItem: Item {
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 16
            spacing: 12

            // Status / Feedback banner
            Rectangle {
                visible: vaultDialog.statusText.length > 0
                Layout.fillWidth: true
                implicitHeight: statusBannerText.implicitHeight + 14
                radius: RoTokens.radiusSm
                color: vaultDialog.statusIsError
                       ? (RoPalette.darkMode ? RoPalette.dangerSoft : RoPalette.alpha(RoPalette.danger, 0.12))
                       : RoPalette.alpha(RoPalette.success, 0.14)
                border.color: vaultDialog.statusIsError ? RoPalette.danger : RoPalette.success
                border.width: 1

                Text {
                    id: statusBannerText
                    anchors.fill: parent
                    anchors.margins: 7
                    text: vaultDialog.statusText
                    color: vaultDialog.statusIsError
                           ? (RoPalette.darkMode ? RoPalette.danger : Qt.darker(RoPalette.danger, 1.2))
                           : RoPalette.success
                    font.pixelSize: 12
                    font.bold: true
                    wrapMode: Text.WordWrap
                }
            }

            // Locked view
            ColumnLayout {
                visible: !vaultDialog.isUnlocked
                Layout.fillWidth: true
                spacing: 10

                Text {
                    text: (vaultDialog.hasVaultManager && !vaultManager.passwordSet)
                          ? qsTr("Create a master password (at least 8 characters) to initialize your encrypted vault:")
                          : qsTr("Enter your master password to unlock encrypted screenshots:")
                    color: vaultDialog.mutedTextColor
                    font.pixelSize: 13
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }

                TextField {
                    id: passField
                    Layout.fillWidth: true
                    echoMode: TextInput.Password
                    placeholderText: qsTr("Vault master password...")
                    placeholderTextColor: vaultDialog.mutedTextColor
                    color: vaultDialog.textColor
                    Accessible.name: qsTr("Vault master password")
                    background: Rectangle {
                        implicitHeight: 38
                        color: vaultDialog.shellColor
                        radius: RoTokens.radiusSm
                        border.color: passField.activeFocus ? vaultDialog.accentColor : vaultDialog.borderColor
                        border.width: passField.activeFocus ? RoTokens.focusRingWidth : 1
                    }
                    onAccepted: vaultDialog.attemptUnlock()
                }
            }

            // Unlocked toolbar
            RowLayout {
                visible: vaultDialog.isUnlocked
                Layout.fillWidth: true
                spacing: 8

                RoButton {
                    visible: vaultDialog.pendingImagePath.length > 0
                    text: qsTr("Encrypt selected")
                    variant: "primary"
                    colors: vaultDialog.colors
                    implicitHeight: 32
                    Accessible.name: qsTr("Encrypt currently selected screenshot into vault")
                    onClicked: vaultDialog.addImageToVault(vaultDialog.pendingImagePath)
                }

                RoButton {
                    text: qsTr("Add image...")
                    colors: vaultDialog.colors
                    implicitHeight: 32
                    Accessible.name: qsTr("Add an image file to the vault")
                    onClicked: addFileDialog.open()
                }

                Item { Layout.fillWidth: true }

                RoButton {
                    text: vaultDialog.showChangePassword ? qsTr("Hide password form") : qsTr("Change password")
                    variant: "ghost"
                    colors: vaultDialog.colors
                    implicitHeight: 32
                    Accessible.name: qsTr("Change vault password")
                    onClicked: {
                        vaultDialog.showChangePassword = !vaultDialog.showChangePassword;
                        if (vaultDialog.showChangePassword)
                            oldPassField.forceActiveFocus();
                    }
                }
            }

            // Inline Change Password Panel
            Rectangle {
                visible: vaultDialog.isUnlocked && vaultDialog.showChangePassword
                Layout.fillWidth: true
                implicitHeight: changePassCol.implicitHeight + 24
                radius: RoTokens.radiusSm
                color: vaultDialog.shellColor
                border.color: vaultDialog.borderColor
                border.width: 1

                ColumnLayout {
                    id: changePassCol
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 8

                    Text {
                        text: qsTr("Change master password")
                        color: vaultDialog.textColor
                        font.pixelSize: 12
                        font.bold: true
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        TextField {
                            id: oldPassField
                            Layout.fillWidth: true
                            echoMode: TextInput.Password
                            placeholderText: qsTr("Current password")
                            placeholderTextColor: vaultDialog.mutedTextColor
                            color: vaultDialog.textColor
                            Accessible.name: qsTr("Current vault password")
                            background: Rectangle {
                                implicitHeight: 34
                                color: RoPalette.codeBg
                                radius: RoTokens.radiusXs
                                border.color: oldPassField.activeFocus ? vaultDialog.accentColor : vaultDialog.borderColor
                            }
                        }
                        TextField {
                            id: newPassField
                            Layout.fillWidth: true
                            echoMode: TextInput.Password
                            placeholderText: qsTr("New password (8+ chars)")
                            placeholderTextColor: vaultDialog.mutedTextColor
                            color: vaultDialog.textColor
                            Accessible.name: qsTr("New vault password")
                            background: Rectangle {
                                implicitHeight: 34
                                color: RoPalette.codeBg
                                radius: RoTokens.radiusXs
                                border.color: newPassField.activeFocus ? vaultDialog.accentColor : vaultDialog.borderColor
                            }
                        }
                        TextField {
                            id: confirmPassField
                            Layout.fillWidth: true
                            echoMode: TextInput.Password
                            placeholderText: qsTr("Confirm new")
                            placeholderTextColor: vaultDialog.mutedTextColor
                            color: vaultDialog.textColor
                            Accessible.name: qsTr("Confirm new vault password")
                            background: Rectangle {
                                implicitHeight: 34
                                color: RoPalette.codeBg
                                radius: RoTokens.radiusXs
                                border.color: confirmPassField.activeFocus ? vaultDialog.accentColor : vaultDialog.borderColor
                            }
                            onAccepted: vaultDialog.attemptChangePassword()
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Item { Layout.fillWidth: true }
                        RoButton {
                            text: qsTr("Cancel")
                            variant: "ghost"
                            colors: vaultDialog.colors
                            implicitHeight: 30
                            onClicked: {
                                vaultDialog.showChangePassword = false;
                                oldPassField.text = "";
                                newPassField.text = "";
                                confirmPassField.text = "";
                            }
                        }
                        RoButton {
                            text: qsTr("Update password")
                            variant: "primary"
                            colors: vaultDialog.colors
                            implicitHeight: 30
                            onClicked: vaultDialog.attemptChangePassword()
                        }
                    }
                }
            }

            // Unlocked Item List
            Rectangle {
                visible: vaultDialog.isUnlocked
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: vaultDialog.shellColor
                radius: RoTokens.radiusSm
                border.color: vaultDialog.borderColor
                border.width: 1
                clip: true

                Text {
                    visible: vaultDialog.vaultItems.length === 0
                    anchors.centerIn: parent
                    width: parent.width - 40
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    text: qsTr("Vault is empty. Use \"Encrypt selected\" or \"Add image...\" to protect sensitive screenshots with AES-256-GCM.")
                    color: vaultDialog.mutedTextColor
                    font.pixelSize: 13
                }

                ListView {
                    id: vaultListView
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 6
                    clip: true
                    visible: vaultDialog.vaultItems.length > 0
                    model: vaultDialog.vaultItems
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    delegate: Rectangle {
                        id: rowCard
                        required property var modelData
                        width: vaultListView.width
                        height: 58
                        radius: RoTokens.radiusSm
                        color: RoPalette.card
                        border.color: vaultDialog.borderColor
                        border.width: 1

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 10
                            spacing: 10

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Text {
                                    text: rowCard.modelData.originalFileName || rowCard.modelData.id
                                    color: vaultDialog.textColor
                                    font.pixelSize: 12
                                    font.bold: true
                                    elide: Text.ElideMiddle
                                    Layout.fillWidth: true
                                }
                                Text {
                                    text: vaultDialog.formatBytes(rowCard.modelData.fileSize) + " · "
                                          + Qt.formatDateTime(rowCard.modelData.encryptedAt, "yyyy-MM-dd HH:mm")
                                    color: vaultDialog.mutedTextColor
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                            }

                            RoButton {
                                visible: vaultDialog.pendingDeletePath !== rowCard.modelData.vaultFilePath
                                text: qsTr("Export")
                                colors: vaultDialog.colors
                                implicitHeight: 30
                                Accessible.name: qsTr("Decrypt and export %1").arg(rowCard.modelData.originalFileName)
                                onClicked: {
                                    vaultDialog._exportTargetVaultPath = rowCard.modelData.vaultFilePath;
                                    exportFileDialog.open();
                                }
                            }

                            RoButton {
                                visible: vaultDialog.pendingDeletePath !== rowCard.modelData.vaultFilePath
                                text: qsTr("Delete")
                                variant: "dangerGhost"
                                colors: vaultDialog.colors
                                implicitHeight: 30
                                Accessible.name: qsTr("Delete %1 from vault").arg(rowCard.modelData.originalFileName)
                                onClicked: vaultDialog.pendingDeletePath = rowCard.modelData.vaultFilePath
                            }

                            RoButton {
                                visible: vaultDialog.pendingDeletePath === rowCard.modelData.vaultFilePath
                                text: qsTr("Confirm delete")
                                variant: "danger"
                                colors: vaultDialog.colors
                                implicitHeight: 30
                                onClicked: {
                                    if (vaultDialog.hasVaultManager) {
                                        if (vaultManager.deleteVaultItem(rowCard.modelData.vaultFilePath)) {
                                            vaultDialog.pendingDeletePath = "";
                                            vaultDialog.refreshItems();
                                            vaultDialog.setStatus(qsTr("Item deleted from vault."), false);
                                        } else {
                                            vaultDialog.setStatus(qsTr("Failed to delete vault item."), true);
                                        }
                                    }
                                }
                            }

                            RoButton {
                                visible: vaultDialog.pendingDeletePath === rowCard.modelData.vaultFilePath
                                text: qsTr("Cancel")
                                variant: "ghost"
                                colors: vaultDialog.colors
                                implicitHeight: 30
                                onClicked: vaultDialog.pendingDeletePath = ""
                            }
                        }
                    }
                }
            }

            Item { visible: !vaultDialog.isUnlocked; Layout.fillHeight: true }
        }
    }

    footer: DialogButtonBox {
        padding: 12
        background: Rectangle { color: vaultDialog.shellColor; radius: vaultDialog.surfaceRadius }
        RoButton {
            text: vaultDialog.isUnlocked ? qsTr("Lock vault") : qsTr("Unlock")
            variant: vaultDialog.isUnlocked ? "danger" : "primary"
            colors: vaultDialog.colors
            implicitHeight: 34
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            onClicked: {
                if (vaultDialog.isUnlocked)
                    vaultDialog.attemptLock();
                else
                    vaultDialog.attemptUnlock();
            }
        }
        RoButton {
            text: qsTr("Close")
            variant: "secondary"
            colors: vaultDialog.colors
            implicitHeight: 34
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }
    }
}
