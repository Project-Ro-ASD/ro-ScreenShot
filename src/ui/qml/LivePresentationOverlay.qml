import "components"
import QtQuick
import QtQuick.Window

Window {
    id: presentationWin
    flags: Qt.WindowStaysOnTopHint | Qt.FramelessWindowHint | Qt.WindowTransparentForInput
    color: "transparent"
    visible: false
    x: 0
    y: 0
    width: Screen.width
    height: Screen.height

    property var presentationEngine: null
    readonly property var effectiveEngine: presentationEngine !== null && presentationEngine !== undefined
        ? presentationEngine
        : (typeof presentationOverlay !== "undefined" ? presentationOverlay : null)

    onEffectiveEngineChanged: laserCanvas.requestPaint()

    Connections {
        target: presentationWin.effectiveEngine
        ignoreUnknownSignals: true
        function onPresentationUpdated() {
            laserCanvas.requestPaint()
        }
        function onLaserActiveChanged() {
            laserCanvas.requestPaint()
        }
    }

    // Laser Pointer Trail Canvas
    Canvas {
        id: laserCanvas
        anchors.fill: parent
        visible: Boolean(presentationWin.effectiveEngine && presentationWin.effectiveEngine.isLaserActive)

        onPaint: {
            const ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)

            const eng = presentationWin.effectiveEngine
            if (!eng || !eng.isLaserActive)
                return

            const trail = eng.laserTrail
            if (!trail || trail.length === 0)
                return

            ctx.lineCap = "round"
            ctx.lineJoin = "round"

            const count = trail.length
            for (let i = 1; i < count; ++i) {
                const prev = trail[i - 1]
                const curr = trail[i]
                const progress = i / Math.max(1, count - 1)
                const radius = curr.radius !== undefined ? curr.radius : 8.0
                const strokeColor = curr.color ? curr.color : "#EF4444"

                // Soft outer halo
                ctx.save()
                ctx.globalAlpha = 0.25 * progress
                ctx.strokeStyle = strokeColor
                ctx.lineWidth = Math.max(2.0, radius * 1.8 * progress)
                ctx.beginPath()
                ctx.moveTo(prev.x, prev.y)
                ctx.lineTo(curr.x, curr.y)
                ctx.stroke()
                ctx.restore()

                // Core laser segment
                ctx.save()
                ctx.globalAlpha = 0.9 * progress
                ctx.strokeStyle = strokeColor
                ctx.lineWidth = Math.max(1.5, radius * 0.75 * progress)
                ctx.beginPath()
                ctx.moveTo(prev.x, prev.y)
                ctx.lineTo(curr.x, curr.y)
                ctx.stroke()
                ctx.restore()
            }

            // Bright laser pointer head at the latest sample
            const head = trail[count - 1]
            const headRadius = head.radius !== undefined ? head.radius : 8.0
            const headColor = head.color ? head.color : "#EF4444"

            ctx.save()
            ctx.globalAlpha = 0.35
            ctx.fillStyle = headColor
            ctx.beginPath()
            ctx.arc(head.x, head.y, headRadius * 1.4, 0, Math.PI * 2)
            ctx.fill()

            ctx.globalAlpha = 0.95
            ctx.fillStyle = headColor
            ctx.beginPath()
            ctx.arc(head.x, head.y, headRadius * 0.6, 0, Math.PI * 2)
            ctx.fill()
            ctx.restore()
        }
    }

    // Keystroke Badge
    Rectangle {
        id: keyBadge
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 48
        anchors.horizontalCenter: parent.horizontalCenter
        visible: presentationWin.effectiveEngine
            ? (presentationWin.effectiveEngine.currentKeystroke !== "" && presentationWin.effectiveEngine.isKeystrokeOverlayActive)
            : false
        height: 52
        radius: 15
        color: RoPalette.alpha(RoPalette.card, 0.878)
        border.color: RoPalette.accent
        border.width: 1
        width: keyText.implicitWidth + 38

        Text {
            id: keyText
            anchors.centerIn: parent
            text: presentationWin.effectiveEngine ? presentationWin.effectiveEngine.currentKeystroke : ""
            color: RoPalette.text
            font.pixelSize: 18
            font.bold: true
        }

        Behavior on opacity {
            NumberAnimation {
                duration: RoTokens.motionFastMs * RoMotionScale.factor
            }
        }
    }
}
