import QtQuick

Item {
    id: root
    property url iconSource: ""
    property color color: RoPalette.accent
    property size sourceSize: Qt.size(20, 20)
    property int fillMode: Image.PreserveAspectFit
    readonly property real _dpr: Math.max(1.0, (typeof Screen !== "undefined" && Screen.devicePixelRatio > 0) ? Screen.devicePixelRatio : 1.0)
    readonly property alias status: iconImage.status
    readonly property alias source: iconImage.source

    implicitWidth: sourceSize.width > 0 ? sourceSize.width : 20
    implicitHeight: sourceSize.height > 0 ? sourceSize.height : 20

    Image {
        id: iconImage
        anchors.fill: parent
        source: root.iconSource.toString().length > 0
                ? "image://ro-theme-icon/" + root.color.toString().replace("#", "") + "/" + root.iconSource.toString().split("/").pop()
                : ""
        sourceSize: Qt.size(
            Math.max(1, Math.round((root.sourceSize.width > 0 ? root.sourceSize.width : root.implicitWidth) * root._dpr)),
            Math.max(1, Math.round((root.sourceSize.height > 0 ? root.sourceSize.height : root.implicitHeight) * root._dpr))
        )
        fillMode: root.fillMode
        smooth: true
        mipmap: true
    }
}
