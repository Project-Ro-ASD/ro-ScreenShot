import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "components"
import "editor"

Item {
    id: root

    property var colors: RoPalette
    property int selectedIndex: -1
    property int _modelRevision: 0
    property var selectedItem: {
        void(_modelRevision)
        if (selectedIndex < 0)
            return null
        var item = libraryManager.getItem(selectedIndex)
        return (item && item.filePath) ? item : null
    }
    property bool isRenameOpen: false
    property string newFileNameInput: ""
    readonly property bool anyModalOpen: root.isRenameOpen
                                         || annotationEditor.visible
                                         || confirmDialog.visible
                                         || devKitDialog.visible
                                         || imageDiffDialog.visible
                                         || mockupFrameDialog.visible
                                         || pdfExportDialog.visible
                                         || vaultDialog.visible

    onSelectedIndexChanged: {
        if (selectedIndex >= 0 && selectedIndex < grid.count && grid.currentIndex !== selectedIndex) {
            grid.currentIndex = selectedIndex
        } else if (selectedIndex < 0 && grid.currentIndex !== -1) {
            grid.currentIndex = -1
        }
    }

    onIsRenameOpenChanged: {
        if (isRenameOpen) {
            renameField.text = root.newFileNameInput
            renameField.forceActiveFocus()
            renameField.selectAll()
        }
    }

    Connections {
        target: libraryManager
        function onModelReset() {
            root._modelRevision++
            if (root.selectedIndex >= libraryManager.rowCount())
                root.selectedIndex = -1
        }
        function onRowsRemoved() {
            root._modelRevision++
            if (root.selectedIndex >= libraryManager.rowCount())
                root.selectedIndex = -1
        }
        function onDataChanged() {
            root._modelRevision++
        }
        function onCountChanged() {
            root._modelRevision++
            if (root.selectedIndex >= libraryManager.rowCount())
                root.selectedIndex = -1
        }
    }

    focus: true
    Keys.onDeletePressed: function(event) {
        if (root.anyModalOpen || searchField.activeFocus)
            return
        event.accepted = true
        if (libraryManager.selectedCount > 0) trashSelectedItems()
        else if (root.selectedIndex >= 0) trashSingleItem(root.selectedIndex)
    }
    Keys.onReturnPressed: function(event) {
        if (root.anyModalOpen || searchField.activeFocus)
            return
        if (root.selectedItem && root.selectedItem.filePath) {
            event.accepted = true
            annotationEditor.open(root.selectedItem.filePath)
        }
    }
    Keys.onEnterPressed: function(event) {
        if (root.anyModalOpen || searchField.activeFocus)
            return
        if (root.selectedItem && root.selectedItem.filePath) {
            event.accepted = true
            annotationEditor.open(root.selectedItem.filePath)
        }
    }
    Keys.onPressed: function(event) {
        if (root.anyModalOpen || searchField.activeFocus)
            return
        if (event.key === Qt.Key_F2 && root.selectedItem) {
            event.accepted = true
            root.newFileNameInput = root.selectedItem.fileName
            root.isRenameOpen = true
        }
    }

    function trashSingleItem(idx) {
        const item = libraryManager.getItem(idx)
        if (item && item.filePath) {
            const fileName = item.fileName
            if (libraryManager.deleteItem(idx)) {
                root.selectedIndex = -1
                snackbar.showMessage(qsTr("%1 moved to trash.").arg(fileName), "info", qsTr("Undo"), function() { libraryManager.undoLastTrash() })
            }
        }
    }
    function trashSelectedItems() {
        var count = libraryManager.selectedCount
        if (libraryManager.trashSelected()) {
            root.selectedIndex = -1
            snackbar.showMessage(qsTr("%1 items moved to trash.").arg(count), "info", qsTr("Undo"), function() { libraryManager.undoLastTrash() })
        }
    }
    function requestPermanentDelete(idx) {
        var item = libraryManager.getItem(idx)
        var name = item ? item.fileName : ""
        confirmDialog.open(qsTr("Delete permanently"), qsTr("\"%1\" will be permanently deleted. This cannot be undone.").arg(name), true, function() {
            if (libraryManager.permanentDeleteItem(idx)) { root.selectedIndex = -1; snackbar.showMessage(qsTr("File permanently deleted."), "success") }
        })
    }
    function requestPermanentDeleteSelected() {
        var count = libraryManager.selectedCount
        confirmDialog.open(qsTr("Delete permanently"), qsTr("%1 selected items will be permanently deleted.").arg(count), true, function() {
            if (libraryManager.permanentDeleteSelected()) { root.selectedIndex = -1; snackbar.showMessage(qsTr("Selected items deleted."), "success") }
        })
    }
    function openCompareDiffDialog() {
        var res = libraryManager.compareSelectedImages()
        if (res && res.success) {
            imageDiffDialog.imagePathA = res.pathA || ""
            imageDiffDialog.imagePathB = res.pathB || ""
            imageDiffDialog.diffStats = res
            imageDiffDialog.splitRatio = 0.5
            imageDiffDialog.open()
        } else {
            snackbar.showMessage((res && res.error) ? res.error : qsTr("Select exactly 2 screenshots to compare."), "error")
        }
    }
    function openDevKitForIndex(idx) {
        if (idx < 0)
            return
        devKitDialog.itemRow = idx
        devKitDialog.tableFormat = "markdown"
        devKitDialog.paletteData = libraryManager.extractPaletteFromItem(idx, 6)
        devKitDialog.extractedTableText = libraryManager.extractTableFromItem(idx, "markdown")
        devKitDialog.open()
    }
    function openMockupForIndex(idx) {
        if (idx < 0)
            return
        mockupFrameDialog.itemRow = idx
        mockupFrameDialog.open()
    }
    function openVaultForItem(path) {
        vaultDialog.pendingImagePath = path || ""
        vaultDialog.open()
    }
    function runCleanDuplicates() {
        var res = libraryManager.findDuplicatesInLibrary(6)
        if (!res || !res.groupCount || res.groupCount === 0) {
            snackbar.showMessage(qsTr("No duplicate screenshots found."), "info")
            return
        }
        const dupPaths = []
        const groups = res.groups || []
        for (let i = 0; i < groups.length; ++i) {
            const dups = groups[i].duplicates || []
            for (let j = 0; j < dups.length; ++j) {
                dupPaths.push(dups[j])
            }
        }
        if (dupPaths.length === 0) {
            snackbar.showMessage(qsTr("No duplicate screenshots found."), "info")
            return
        }
        confirmDialog.open(
            qsTr("Clean duplicates"),
            qsTr("Found %1 duplicate groups (%2 files, %3 reclaimable). Move duplicates to trash?")
                .arg(res.groupCount).arg(dupPaths.length).arg(res.totalReclaimableFormatted || "0 B"),
            true,
            function() {
                let removed = 0
                for (let k = 0; k < dupPaths.length; ++k) {
                    if (libraryManager.deleteItemByPath(dupPaths[k]))
                        removed++
                }
                root.selectedIndex = -1
                snackbar.showMessage(qsTr("Moved %1 duplicate files to trash.").arg(removed), "success")
            }
        )
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // ── Toolbar ──
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: toolbarCol.implicitHeight + 16
                color: colors.card
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: colors.border }

                ColumnLayout {
                    id: toolbarCol
                    anchors.fill: parent
                    anchors.leftMargin: 16; anchors.rightMargin: 16
                    anchors.topMargin: 8; anchors.bottomMargin: 8
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        Rectangle {
                            Layout.preferredWidth: 210; Layout.preferredHeight: 34
                            color: colors.codeBg; border.color: searchField.activeFocus ? colors.accent : colors.border; border.width: searchField.activeFocus ? RoTokens.focusRingWidth : 1; radius: RoTokens.radiusSm
                            RowLayout {
                                anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 8; spacing: 6
                                RoIcon { iconSource: "qrc:/qt/qml/ro_screenshot/assets/icon-search.svg"; sourceSize.width: 13; sourceSize.height: 13; Layout.preferredWidth: 13; Layout.preferredHeight: 13; opacity: 0.7 }
                                TextField {
                                    id: searchField
                                    Layout.fillWidth: true
                                    placeholderText: qsTr("Search screenshots...")
                                    placeholderTextColor: colors.textMuted
                                    color: colors.text; font.pixelSize: 13
                                    Accessible.name: qsTr("Search screenshots")
                                    background: Item {}
                                    onTextChanged: libraryManager.searchQuery = text
                                }
                                Button {
                                    id: clearSearchBtn
                                    visible: searchField.text.length > 0
                                    flat: true
                                    hoverEnabled: true
                                    implicitWidth: 20; implicitHeight: 20
                                    Accessible.name: qsTr("Clear search")
                                    onClicked: searchField.text = ""
                                    contentItem: Text { text: "✕"; color: colors.textSoft; font.pixelSize: 11; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                                    background: Rectangle { radius: 4; color: clearSearchBtn.hovered ? colors.cardHover : "transparent" }
                                }
                            }
                        }

                        RowLayout {
                            spacing: 4
                            Repeater {
                                model: [
                                    { label: qsTr("All"), filter: 0 },
                                    { label: qsTr("Today"), filter: 1 },
                                    { label: qsTr("Week"), filter: 3 },
                                    { label: qsTr("Month"), filter: 5 }
                                ]
                                delegate: Button {
                                    id: dateChip
                                    required property var modelData
                                    text: dateChip.modelData.label
                                    checkable: true
                                    checked: libraryManager.dateFilter === dateChip.modelData.filter
                                    hoverEnabled: true
                                    focusPolicy: Qt.StrongFocus
                                    Accessible.name: qsTr("Date filter: %1").arg(dateChip.modelData.label)
                                    onClicked: libraryManager.dateFilter = dateChip.modelData.filter
                                    contentItem: Text { text: dateChip.text; color: dateChip.checked ? RoPalette.selectionText : colors.textSoft; font.pixelSize: 11; font.bold: dateChip.checked; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                                    background: Rectangle {
                                        implicitWidth: 56; implicitHeight: 28
                                        color: dateChip.checked ? colors.accent : (dateChip.hovered ? colors.cardHover : "transparent")
                                        border.color: dateChip.activeFocus ? (dateChip.checked ? colors.text : colors.accent) : "transparent"
                                        border.width: dateChip.activeFocus ? RoTokens.focusRingWidth : 0
                                        radius: 7
                                    }
                                }
                            }
                        }

                        ComboBox {
                            id: sortCombo
                            model: [ qsTr("Newest"), qsTr("Oldest"), qsTr("Name A–Z"), qsTr("Name Z–A"), qsTr("Largest"), qsTr("Smallest"), qsTr("Resolution") ]
                            currentIndex: Math.min(libraryManager.sortOrder, 6)
                            onActivated: function(idx) { libraryManager.sortOrder = idx }
                            implicitWidth: 118; implicitHeight: 30
                            Accessible.name: qsTr("Sort screenshots")
                            contentItem: Text { text: sortCombo.displayText; color: colors.textMuted; font.pixelSize: 11; verticalAlignment: Text.AlignVCenter; leftPadding: 10; elide: Text.ElideRight }
                            background: Rectangle {
                                color: colors.codeBg
                                border.color: sortCombo.activeFocus ? colors.accent : colors.border
                                border.width: sortCombo.activeFocus ? RoTokens.focusRingWidth : 1
                                radius: 7
                            }
                        }

                        Item { Layout.fillWidth: true }

                        Text { text: qsTr("%1 items · %2").arg(libraryManager.count).arg(libraryManager.totalStorageSize); color: colors.textMuted; font.pixelSize: 11 }

                        RoButton {
                            text: qsTr("Vault")
                            variant: "ghost"
                            colors: root.colors
                            implicitHeight: 30
                            leftPadding: 10; rightPadding: 10
                            Accessible.name: qsTr("Open encrypted vault")
                            onClicked: root.openVaultForItem(root.selectedItem ? root.selectedItem.filePath : "")
                        }

                        AccessibleIconButton {
                            iconSource: "assets/icon-refresh.svg"; iconSize: 15; colors: root.colors
                            tooltipText: qsTr("Refresh"); onClicked: libraryManager.refresh()
                        }
                    }

                    // Secondary filter row: Format chips + Favorites filter
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Text { text: qsTr("Format:"); color: colors.textMuted; font.pixelSize: 11 }

                        Repeater {
                            model: [
                                { label: qsTr("All"), filter: 0 },
                                { label: "PNG", filter: 1 },
                                { label: "JPG", filter: 2 },
                                { label: "WEBP", filter: 3 }
                            ]
                            delegate: Button {
                                id: fmtChip
                                required property var modelData
                                text: fmtChip.modelData.label
                                checkable: true
                                checked: libraryManager.formatFilter === fmtChip.modelData.filter
                                hoverEnabled: true
                                focusPolicy: Qt.StrongFocus
                                Accessible.name: qsTr("Format filter: %1").arg(fmtChip.modelData.label)
                                onClicked: libraryManager.formatFilter = fmtChip.modelData.filter
                                contentItem: Text {
                                    text: fmtChip.text
                                    color: fmtChip.checked ? RoPalette.selectionText : colors.textSoft
                                    font.pixelSize: 11
                                    font.bold: fmtChip.checked
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                                background: Rectangle {
                                    implicitWidth: 50; implicitHeight: 24
                                    color: fmtChip.checked ? colors.accent : (fmtChip.hovered ? colors.cardHover : colors.codeBg)
                                    border.color: fmtChip.activeFocus ? (fmtChip.checked ? colors.text : colors.accent) : (fmtChip.checked ? "transparent" : colors.border)
                                    border.width: fmtChip.activeFocus ? RoTokens.focusRingWidth : 1
                                    radius: 6
                                }
                            }
                        }

                        Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 16; color: colors.border }

                        Button {
                            id: favFilterBtn
                            text: libraryManager.favoritesOnly ? qsTr("★ Favorites") : qsTr("☆ Favorites")
                            checkable: true
                            checked: libraryManager.favoritesOnly
                            hoverEnabled: true
                            focusPolicy: Qt.StrongFocus
                            Accessible.name: qsTr("Filter favorites only")
                            onClicked: libraryManager.favoritesOnly = !libraryManager.favoritesOnly
                            contentItem: Text {
                                text: favFilterBtn.text
                                color: favFilterBtn.checked ? RoPalette.selectionText : colors.textSoft
                                font.pixelSize: 11
                                font.bold: favFilterBtn.checked
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                implicitWidth: 92; implicitHeight: 24
                                color: favFilterBtn.checked ? colors.accent : (favFilterBtn.hovered ? colors.cardHover : colors.codeBg)
                                border.color: favFilterBtn.activeFocus ? (favFilterBtn.checked ? colors.text : colors.accent) : (favFilterBtn.checked ? "transparent" : colors.border)
                                border.width: favFilterBtn.activeFocus ? RoTokens.focusRingWidth : 1
                                radius: 6
                            }
                        }

                        Item { Layout.fillWidth: true }
                    }
                }
            }

            // ── Selection bar ──
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: libraryManager.selectedCount > 0 ? Math.max(42, selectionFlow.implicitHeight + 14) : 0
                visible: height > 0
                clip: true
                color: colors.accentSoft
                Behavior on Layout.preferredHeight { NumberAnimation { duration: RoTokens.motionFastMs * RoMotionScale.factor } }

                Flow {
                    id: selectionFlow
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    spacing: 8

                    Text {
                        height: 28
                        verticalAlignment: Text.AlignVCenter
                        text: qsTr("%1 selected").arg(libraryManager.selectedCount)
                        color: colors.accent
                        font.pixelSize: 12
                        font.bold: true
                    }
                    RoButton {
                        text: qsTr("Select all")
                        variant: "ghost"
                        colors: root.colors
                        implicitHeight: 28
                        leftPadding: 8; rightPadding: 8
                        onClicked: libraryManager.selectAll()
                    }
                    RoButton {
                        text: qsTr("Clear")
                        variant: "ghost"
                        colors: root.colors
                        implicitHeight: 28
                        leftPadding: 8; rightPadding: 8
                        onClicked: libraryManager.clearSelection()
                    }
                    RoButton {
                        visible: libraryManager.selectedCount === 2
                        text: qsTr("Compare Diff")
                        variant: "primary"
                        colors: root.colors
                        implicitHeight: 28
                        leftPadding: 10; rightPadding: 10
                        onClicked: root.openCompareDiffDialog()
                    }
                    RoButton {
                        text: qsTr("Export PDF")
                        variant: "secondary"
                        colors: root.colors
                        implicitHeight: 28
                        leftPadding: 10; rightPadding: 10
                        onClicked: {
                            pdfExportDialog.selectedCount = libraryManager.selectedCount
                            pdfExportDialog.open()
                        }
                    }
                    RoButton {
                        text: qsTr("Clean Duplicates")
                        variant: "secondary"
                        colors: root.colors
                        implicitHeight: 28
                        leftPadding: 10; rightPadding: 10
                        onClicked: root.runCleanDuplicates()
                    }
                    RoButton {
                        text: qsTr("Move to trash")
                        variant: "dangerGhost"
                        colors: root.colors
                        implicitHeight: 28
                        leftPadding: 10; rightPadding: 10
                        onClicked: root.trashSelectedItems()
                    }
                    RoButton {
                        text: qsTr("Delete Permanently")
                        variant: "danger"
                        colors: root.colors
                        implicitHeight: 28
                        leftPadding: 10; rightPadding: 10
                        onClicked: root.requestPermanentDeleteSelected()
                    }
                }
            }

            // ── Grid ──
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                RowLayout {
                    anchors.top: parent.top; anchors.horizontalCenter: parent.horizontalCenter; anchors.topMargin: 10
                    visible: libraryManager.isScanning; spacing: 8; z: 10
                    BusyIndicator { implicitWidth: 16; implicitHeight: 16; running: libraryManager.isScanning }
                    Text { text: qsTr("Scanning..."); color: colors.accent; font.pixelSize: 12 }
                }

                ColumnLayout {
                    anchors.centerIn: parent; spacing: 8
                    visible: libraryManager.count === 0 && !libraryManager.isScanning
                    width: 320
                    RoIcon { iconSource: "qrc:/qt/qml/ro_screenshot/assets/icon-gallery-empty.svg"; sourceSize.width: 44; sourceSize.height: 44; Layout.alignment: Qt.AlignHCenter; opacity: 0.6 }
                    Text { text: libraryManager.searchQuery.length > 0 ? qsTr("No results for \"%1\"").arg(libraryManager.searchQuery) : qsTr("No screenshots yet"); color: colors.text; font.pixelSize: 15; font.bold: true; Layout.alignment: Qt.AlignHCenter }
                    Text { text: qsTr("Use Region or Fullscreen capture to get started."); color: colors.textMuted; font.pixelSize: 12; Layout.alignment: Qt.AlignHCenter; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    RoButton { visible: libraryManager.searchQuery.length > 0; text: qsTr("Clear search"); colors: root.colors; Layout.alignment: Qt.AlignHCenter; onClicked: searchField.text = "" }
                }

                GridView {
                    id: grid
                    anchors.fill: parent; anchors.margins: 16
                    cellWidth: 224; cellHeight: 196; clip: true
                    visible: libraryManager.count > 0
                    model: libraryManager
                    keyNavigationEnabled: true
                    keyNavigationWraps: false
                    highlightFollowsCurrentItem: true
                    activeFocusOnTab: true
                    focus: true
                    currentIndex: -1
                    Accessible.role: Accessible.List
                    Accessible.name: qsTr("Screenshots gallery")
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    onCurrentIndexChanged: {
                        if (currentIndex >= 0 && currentIndex < count && root.selectedIndex !== currentIndex) {
                            root.selectedIndex = currentIndex
                        }
                    }

                    Keys.onReturnPressed: function(event) {
                        if (root.anyModalOpen)
                            return
                        if (grid.currentIndex >= 0) {
                            const item = libraryManager.getItem(grid.currentIndex)
                            if (item && item.filePath) {
                                event.accepted = true
                                annotationEditor.open(item.filePath)
                            }
                        }
                    }
                    Keys.onEnterPressed: function(event) {
                        if (root.anyModalOpen)
                            return
                        if (grid.currentIndex >= 0) {
                            const item = libraryManager.getItem(grid.currentIndex)
                            if (item && item.filePath) {
                                event.accepted = true
                                annotationEditor.open(item.filePath)
                            }
                        }
                    }
                    Keys.onDeletePressed: function(event) {
                        if (root.anyModalOpen)
                            return
                        event.accepted = true
                        if (libraryManager.selectedCount > 0) root.trashSelectedItems()
                        else if (grid.currentIndex >= 0) root.trashSingleItem(grid.currentIndex)
                    }
                    Keys.onPressed: function(event) {
                        if (root.anyModalOpen)
                            return
                        if (event.key === Qt.Key_F2 && grid.currentIndex >= 0) {
                            const item = libraryManager.getItem(grid.currentIndex)
                            if (item && item.fileName) {
                                event.accepted = true
                                root.selectedIndex = grid.currentIndex
                                root.newFileNameInput = item.fileName
                                root.isRenameOpen = true
                            }
                        }
                    }

                    delegate: Rectangle {
                        id: cardDelegate
                        width: 210; height: 182
                        readonly property bool isCurrentFocus: grid.activeFocus && grid.currentIndex === index
                        color: model.isSelected ? colors.selected : (root.selectedIndex === index ? colors.cardHover : colors.card)
                        border.color: (isCurrentFocus || model.isSelected || root.selectedIndex === index) ? colors.accent : (itemMouse.containsMouse ? colors.accentMuted : colors.border)
                        border.width: isCurrentFocus ? RoTokens.focusRingWidth : ((model.isSelected || root.selectedIndex === index) ? 1.5 : 1)
                        radius: 10
                        Accessible.role: Accessible.ListItem
                        Accessible.name: model.fileName

                        MouseArea {
                            id: itemMouse
                            anchors.fill: parent; hoverEnabled: true
                            onClicked: function(mouse) {
                                grid.forceActiveFocus()
                                grid.currentIndex = index
                                if (mouse.modifiers & Qt.ControlModifier) libraryManager.toggleSelection(index)
                                else root.selectedIndex = index
                            }
                            onDoubleClicked: annotationEditor.open(model.filePath)
                        }
                        ColumnLayout {
                            anchors.fill: parent; anchors.margins: 8; spacing: 6
                            Rectangle {
                                Layout.fillWidth: true; Layout.fillHeight: true
                                color: colors.codeBg; radius: RoTokens.radiusXs; clip: true
                                Image { anchors.fill: parent; source: model.thumbnailUrl; sourceSize: Qt.size(320, 240); fillMode: Image.PreserveAspectFit; asynchronous: true; cache: true }

                                // Favorite star toggle (top-left)
                                Rectangle {
                                    anchors.top: parent.top; anchors.left: parent.left; anchors.margins: 6
                                    width: 22; height: 22; radius: 11
                                    color: model.isFavorite ? colors.card : (itemMouse.containsMouse ? RoPalette.alpha(colors.card, 0.9) : "transparent")
                                    border.color: model.isFavorite ? colors.warning : colors.border
                                    border.width: 1
                                    visible: itemMouse.containsMouse || model.isFavorite
                                    Text {
                                        anchors.centerIn: parent
                                        text: model.isFavorite ? "★" : "☆"
                                        color: model.isFavorite ? colors.warning : colors.textMuted
                                        font.pixelSize: 12
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: libraryManager.toggleFavorite(index)
                                    }
                                }

                                // Multi-select checkbox (top-right)
                                Rectangle {
                                    anchors.top: parent.top; anchors.right: parent.right; anchors.margins: 6
                                    width: 22; height: 22; radius: 11
                                    color: model.isSelected ? colors.accent : (itemMouse.containsMouse ? colors.card : "transparent")
                                    border.color: model.isSelected ? "transparent" : colors.border
                                    border.width: 1
                                    visible: itemMouse.containsMouse || model.isSelected
                                    Text { anchors.centerIn: parent; text: "✓"; color: model.isSelected ? RoPalette.selectionText : colors.textSoft; font.pixelSize: 11; font.bold: true }
                                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: libraryManager.toggleSelection(index) }
                                }

                                // Format badge (bottom-right)
                                Rectangle {
                                    anchors.bottom: parent.bottom; anchors.right: parent.right; anchors.margins: 6
                                    implicitWidth: formatText.implicitWidth + 10; height: 17; radius: 4
                                    color: RoPalette.alpha(RoPalette.text, 0.82)
                                    Text { id: formatText; anchors.centerIn: parent; text: model.format; color: RoPalette.card; font.pixelSize: 9; font.bold: true; font.family: "monospace" }
                                }
                            }
                            Text { text: model.fileName; color: colors.text; font.pixelSize: 11; font.bold: true; elide: Text.ElideMiddle; Layout.fillWidth: true }
                            RowLayout {
                                Layout.fillWidth: true
                                Text { text: model.formattedDate; color: colors.textMuted; font.pixelSize: 10; Layout.fillWidth: true; elide: Text.ElideRight }
                                Text { text: model.formattedSize; color: colors.textSoft; font.pixelSize: 10; font.family: "monospace" }
                            }
                        }
                    }
                }
            }
        }

        // ── Detail panel ──
        Rectangle {
            Layout.preferredWidth: (root.selectedItem && libraryManager.selectedCount <= 1) ? 304 : 0
            Layout.fillHeight: true
            color: colors.card
            visible: Boolean(root.selectedItem && libraryManager.selectedCount <= 1)
            clip: true
            Behavior on Layout.preferredWidth { NumberAnimation { duration: RoTokens.motionFastMs * RoMotionScale.factor } }
            Rectangle { anchors.left: parent.left; width: 1; height: parent.height; color: colors.border }

            ScrollView {
                anchors.fill: parent
                contentWidth: availableWidth
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                visible: root.selectedItem !== null

                ColumnLayout {
                    width: parent.width - 32
                    x: 16
                    y: 16
                    spacing: 12

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        Text { text: qsTr("Details"); color: colors.text; font.pixelSize: 14; font.bold: true; Layout.fillWidth: true }
                        Button {
                            id: detailFavBtn
                            flat: true
                            hoverEnabled: true
                            focusPolicy: Qt.StrongFocus
                            implicitWidth: 28; implicitHeight: 28
                            Accessible.name: (root.selectedItem && root.selectedItem.isFavorite) ? qsTr("Remove from favorites") : qsTr("Add to favorites")
                            ToolTip.visible: hovered
                            ToolTip.text: Accessible.name
                            onClicked: if (root.selectedIndex >= 0) libraryManager.toggleFavorite(root.selectedIndex)
                            contentItem: Text {
                                text: (root.selectedItem && root.selectedItem.isFavorite) ? "★" : "☆"
                                color: (root.selectedItem && root.selectedItem.isFavorite) ? colors.warning : colors.textMuted
                                font.pixelSize: 15
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                radius: 6
                                color: detailFavBtn.hovered ? colors.cardHover : "transparent"
                                border.color: detailFavBtn.activeFocus ? colors.accent : "transparent"
                                border.width: detailFavBtn.activeFocus ? RoTokens.focusRingWidth : 0
                            }
                        }
                        Button {
                            id: closeDetailBtn
                            flat: true
                            hoverEnabled: true
                            focusPolicy: Qt.StrongFocus
                            implicitWidth: 28; implicitHeight: 28
                            Accessible.name: qsTr("Close details")
                            onClicked: root.selectedIndex = -1
                            contentItem: Text { text: "✕"; color: colors.textSoft; font.pixelSize: 13; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                            background: Rectangle {
                                radius: 6
                                color: closeDetailBtn.hovered ? colors.cardHover : "transparent"
                                border.color: closeDetailBtn.activeFocus ? colors.accent : "transparent"
                                border.width: closeDetailBtn.activeFocus ? RoTokens.focusRingWidth : 0
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true; Layout.preferredHeight: 146
                        color: colors.codeBg; radius: RoTokens.radiusSm; border.color: colors.border; border.width: 1; clip: true
                        Image { anchors.fill: parent; source: root.selectedItem ? root.selectedItem.thumbnailUrl : ""; fillMode: Image.PreserveAspectFit; asynchronous: true }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onDoubleClicked: if (root.selectedItem) annotationEditor.open(root.selectedItem.filePath) }
                    }

                    Text { text: root.selectedItem ? root.selectedItem.fileName : ""; color: colors.text; font.pixelSize: 12; font.bold: true; wrapMode: Text.WrapAnywhere; Layout.fillWidth: true }

                    GridLayout {
                        Layout.fillWidth: true; columns: 2; rowSpacing: 6; columnSpacing: 12
                        Text { text: qsTr("Size"); color: colors.textMuted; font.pixelSize: 11 }
                        Text { text: root.selectedItem ? root.selectedItem.formattedSize : ""; color: colors.textMuted; font.pixelSize: 11; Layout.alignment: Qt.AlignRight }
                        Text { text: qsTr("Resolution"); color: colors.textMuted; font.pixelSize: 11 }
                        Text { text: root.selectedItem ? root.selectedItem.resolution : ""; color: colors.textMuted; font.pixelSize: 11; Layout.alignment: Qt.AlignRight }
                        Text { text: qsTr("Date"); color: colors.textMuted; font.pixelSize: 11 }
                        Text { text: root.selectedItem ? root.selectedItem.formattedDate : ""; color: colors.textMuted; font.pixelSize: 11; Layout.alignment: Qt.AlignRight }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 8
                        RoButton { Layout.fillWidth: true; text: qsTr("Edit & Annotate"); variant: "primary"; colors: root.colors; onClicked: if (root.selectedItem) annotationEditor.open(root.selectedItem.filePath) }
                        RoButton {
                            Layout.fillWidth: true
                            text: qsTr("Copy to clipboard")
                            colors: root.colors
                            onClicked: if (root.selectedIndex >= 0) {
                                if (libraryManager.copyToClipboard(root.selectedIndex))
                                    snackbar.showMessage(qsTr("Copied to clipboard."), "success")
                                else
                                    snackbar.showMessage(qsTr("Failed to copy to clipboard."), "error")
                            }
                        }
                        RowLayout {
                            Layout.fillWidth: true; spacing: 8
                            RoButton { Layout.fillWidth: true; text: qsTr("Show in folder"); colors: root.colors; onClicked: if (root.selectedIndex >= 0) libraryManager.openInFolder(root.selectedIndex) }
                            RoButton { Layout.fillWidth: true; text: qsTr("Rename"); colors: root.colors; onClicked: if (root.selectedItem) { root.newFileNameInput = root.selectedItem.fileName; root.isRenameOpen = true } }
                        }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: colors.border; Layout.topMargin: 2; Layout.bottomMargin: 2 }

                        Text { text: qsTr("Tools"); color: colors.textMuted; font.pixelSize: 11; font.bold: true }
                        RowLayout {
                            Layout.fillWidth: true; spacing: 8
                            RoButton {
                                Layout.fillWidth: true
                                text: qsTr("Mockup")
                                colors: root.colors
                                implicitHeight: 34
                                onClicked: root.openMockupForIndex(root.selectedIndex)
                            }
                            RoButton {
                                Layout.fillWidth: true
                                text: qsTr("Vault")
                                colors: root.colors
                                implicitHeight: 34
                                onClicked: root.openVaultForItem(root.selectedItem ? root.selectedItem.filePath : "")
                            }
                        }
                        RoButton {
                            Layout.fillWidth: true
                            text: qsTr("DevKit OCR / Palette")
                            colors: root.colors
                            implicitHeight: 34
                            onClicked: root.openDevKitForIndex(root.selectedIndex)
                        }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: colors.border; Layout.topMargin: 2; Layout.bottomMargin: 2 }

                        RoButton { Layout.fillWidth: true; text: qsTr("Move to trash"); variant: "dangerGhost"; colors: root.colors; onClicked: if (root.selectedIndex >= 0) root.trashSingleItem(root.selectedIndex) }
                        Button {
                            id: permDeleteLink
                            flat: true
                            Layout.alignment: Qt.AlignHCenter
                            Accessible.name: qsTr("Delete permanently")
                            onClicked: if (root.selectedIndex >= 0) root.requestPermanentDelete(root.selectedIndex)
                            contentItem: Text { text: qsTr("Delete permanently..."); color: colors.textMuted; font.pixelSize: 11; horizontalAlignment: Text.AlignHCenter }
                            background: Rectangle { radius: 4; color: permDeleteLink.hovered ? colors.cardHover : "transparent" }
                        }
                        Item { Layout.preferredHeight: 12 }
                    }
                }
            }
        }
    }

    // Rename modal
    Rectangle {
        anchors.fill: parent; color: RoPalette.scrim; opacity: root.isRenameOpen ? 0.5 : 0.0; visible: opacity > 0.0; z: 499
        Behavior on opacity { NumberAnimation { duration: RoTokens.motionFastMs * RoMotionScale.factor } }
        MouseArea { anchors.fill: parent; onClicked: root.isRenameOpen = false }
    }
    Rectangle {
        width: 360; implicitHeight: renameCol.implicitHeight + 40
        anchors.centerIn: parent; radius: RoTokens.radiusMd; color: colors.card; border.color: colors.border; border.width: 1
        visible: root.isRenameOpen; z: 500
        ColumnLayout {
            id: renameCol; anchors.fill: parent; anchors.margins: 20; spacing: 12
            Text { text: qsTr("Rename file"); color: colors.text; font.pixelSize: 14; font.bold: true }
            TextField {
                id: renameField; Layout.fillWidth: true; text: root.newFileNameInput; color: colors.text; placeholderTextColor: colors.textMuted; font.pixelSize: 13
                Accessible.name: qsTr("New file name")
                background: Rectangle { implicitHeight: 36; color: colors.codeBg; border.color: renameField.activeFocus ? colors.accent : colors.border; border.width: renameField.activeFocus ? RoTokens.focusRingWidth : 1; radius: RoTokens.radiusSm }
                Keys.onEscapePressed: root.isRenameOpen = false
                onAccepted: {
                    var res = libraryManager.renameItem(root.selectedIndex, text)
                    if (res.success) { root.isRenameOpen = false; snackbar.showMessage(qsTr("File renamed."), "success") }
                    else snackbar.showMessage(res.error || qsTr("Rename failed."), "error")
                }
            }
            RowLayout {
                Layout.fillWidth: true; spacing: 8
                Item { Layout.fillWidth: true }
                RoButton { text: qsTr("Cancel"); variant: "ghost"; colors: root.colors; implicitWidth: 84; onClicked: root.isRenameOpen = false }
                RoButton {
                    text: qsTr("Save"); variant: "primary"; colors: root.colors; implicitWidth: 84
                    onClicked: {
                        var res = libraryManager.renameItem(root.selectedIndex, renameField.text)
                        if (res.success) { root.isRenameOpen = false; snackbar.showMessage(qsTr("File renamed."), "success") }
                        else snackbar.showMessage(res.error || qsTr("Rename failed."), "error")
                    }
                }
            }
        }
    }

    // Wired dialogs (Roadmap #6)
    DevKitDialog {
        id: devKitDialog
        colors: root.colors
    }
    ImageDiffDialog {
        id: imageDiffDialog
        colors: root.colors
    }
    MockupFrameDialog {
        id: mockupFrameDialog
        colors: root.colors
        onExportRequested: function(row, preset, padding) {
            var outPath = libraryManager.exportWithMockupFrame(row, preset, padding)
            if (outPath && outPath.length > 0)
                snackbar.showMessage(qsTr("Mockup exported successfully."), "success")
            else
                snackbar.showMessage(qsTr("Failed to export mockup."), "error")
        }
    }
    PdfExportDialog {
        id: pdfExportDialog
        colors: root.colors
        onGenerateRequested: function(title, notes, outputPath) {
            if (libraryManager.generatePdfReportFromSelected(outputPath, title, notes))
                snackbar.showMessage(qsTr("PDF report generated."), "success")
            else
                snackbar.showMessage(qsTr("Failed to generate PDF report."), "error")
        }
    }
    VaultDialog {
        id: vaultDialog
        colors: root.colors
    }

    AnnotationEditor {
        id: annotationEditor; colors: root.colors
        onSaved: function(path) { libraryManager.refresh(); snackbar.showMessage(qsTr("Annotation saved."), "success") }
    }
    ConfirmDialog { id: confirmDialog; colors: root.colors; z: 2000 }
    AppSnackbar { id: snackbar; colors: root.colors }
}
