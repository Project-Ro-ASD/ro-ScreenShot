import "../components"
import QtQuick
import QtQuick.Controls

Item {
    id: canvasArea

    property string imageSource: ""
    property int currentTool: 5
    property color strokeColor: "#C4475D"
    property real strokeWidth: 3.0

    // Annotations stored in normalized (0..1) coordinates relative to imageViewport.
    property var annotations: []
    property var currentPath: [] // Normalized points for active pen / highlighter
    property point startPoint: Qt.point(0, 0)
    property point endPoint: Qt.point(0, 0)
    property bool isDrawing: false
    property int stepCounter: 1

    // Selection state (Tool 0)
    property int selectedIndex: -1
    property bool isDraggingSelection: false
    property point dragStartPoint: Qt.point(0, 0)
    property var dragSnapshot: null
    property bool dragMoved: false

    // Crop state (Tool 1)
    property bool hasCrop: false
    property bool isCropping: false
    property real cropNx: 0.0
    property real cropNy: 0.0
    property real cropNw: 1.0
    property real cropNh: 1.0
    property real cropPreviewNx: 0.0
    property real cropPreviewNy: 0.0
    property real cropPreviewNw: 0.0
    property real cropPreviewNh: 0.0
    readonly property rect cropRect: Qt.rect(cropNx, cropNy, cropNw, cropNh)

    // Inline Text input state (Tool 8)
    property bool textEditing: false
    property real textInputX: 0
    property real textInputY: 0
    property real textInputNx: 0
    property real textInputNy: 0

    property var undoStack: []
    property var redoStack: []

    signal changed()

    readonly property string resolvedImageUrl: canvasArea.imageSource
        ? ("file://" + encodeURI(canvasArea.imageSource).replace(/#/g, "%23").replace(/\?/g, "%3F"))
        : ""
    readonly property real imageViewportX: bgImage.x + (bgImage.width - bgImage.paintedWidth) / 2
    readonly property real imageViewportY: bgImage.y + (bgImage.height - bgImage.paintedHeight) / 2
    readonly property real imageViewportWidth: bgImage.paintedWidth
    readonly property real imageViewportHeight: bgImage.paintedHeight

    onCurrentToolChanged: {
        if (textEditing)
            commitTextInput()
        if (currentTool !== 0 && selectedIndex !== -1) {
            selectedIndex = -1
            paintCanvas.requestPaint()
        }
    }

    onResolvedImageUrlChanged: {
        if (resolvedImageUrl.length > 0) {
            paintCanvas.loadImage(resolvedImageUrl)
        }
    }

    onImageViewportXChanged: paintCanvas.requestPaint()
    onImageViewportYChanged: paintCanvas.requestPaint()
    onImageViewportWidthChanged: paintCanvas.requestPaint()
    onImageViewportHeightChanged: paintCanvas.requestPaint()

    function toNormX(px) {
        return imageViewportWidth > 0 ? (px - imageViewportX) / imageViewportWidth : 0
    }
    function toNormY(py) {
        return imageViewportHeight > 0 ? (py - imageViewportY) / imageViewportHeight : 0
    }
    function toNormW(pw) {
        return imageViewportWidth > 0 ? pw / imageViewportWidth : 0
    }
    function toNormH(ph) {
        return imageViewportHeight > 0 ? ph / imageViewportHeight : 0
    }
    function fromNormX(nx) {
        return imageViewportX + nx * imageViewportWidth
    }
    function fromNormY(ny) {
        return imageViewportY + ny * imageViewportHeight
    }
    function fromNormW(nw) {
        return nw * imageViewportWidth
    }
    function fromNormH(nh) {
        return nh * imageViewportHeight
    }

    function itemScale(item) {
        if (item && item.refWidth && item.refWidth > 0 && imageViewportWidth > 0)
            return imageViewportWidth / item.refWidth
        return 1.0
    }

    function isLightColor(colorVal) {
        const s = colorVal ? colorVal.toString() : "#000000"
        if (s.charAt(0) === "#") {
            let hex = s.slice(1)
            if (hex.length === 8)
                hex = hex.slice(2)
            if (hex.length === 6) {
                const r = parseInt(hex.slice(0, 2), 16) / 255.0
                const g = parseInt(hex.slice(2, 4), 16) / 255.0
                const b = parseInt(hex.slice(4, 6), 16) / 255.0
                return (0.2126 * r + 0.7152 * g + 0.0722 * b) > 0.55
            }
        }
        return false
    }

    function contrastTextColor(colorVal) {
        return isLightColor(colorVal) ? "#000000" : "#FFFFFF"
    }

    function syncStepCounter() {
        let maxStep = 0
        for (let i = 0; i < annotations.length; ++i) {
            if (annotations[i].type === "step" && annotations[i].number > maxStep) {
                maxStep = annotations[i].number
            }
        }
        stepCounter = maxStep + 1
    }

    function createSnapshot() {
        return {
            annotations: JSON.parse(JSON.stringify(annotations)),
            hasCrop: hasCrop,
            cropNx: cropNx,
            cropNy: cropNy,
            cropNw: cropNw,
            cropNh: cropNh
        }
    }

    function applySnapshot(snap) {
        if (Array.isArray(snap)) {
            annotations = snap
        } else if (snap) {
            annotations = snap.annotations || []
            hasCrop = !!snap.hasCrop
            cropNx = snap.cropNx !== undefined ? snap.cropNx : 0.0
            cropNy = snap.cropNy !== undefined ? snap.cropNy : 0.0
            cropNw = snap.cropNw !== undefined ? snap.cropNw : 1.0
            cropNh = snap.cropNh !== undefined ? snap.cropNh : 1.0
        }
        selectedIndex = -1
        syncStepCounter()
        paintCanvas.requestPaint()
        canvasArea.changed()
    }

    function annotationDataUrl() {
        if (textEditing)
            commitTextInput()
        return paintCanvas.toDataURL("image/png")
    }

    function pngDimensionsFromDataUrl(dataUrl) {
        if (!dataUrl)
            return { width: 0, height: 0 }
        const comma = dataUrl.indexOf(",")
        if (comma < 0)
            return { width: 0, height: 0 }
        const b64 = dataUrl.slice(comma + 1, comma + 45)
        try {
            const bin = Qt.atob(b64)
            if (bin.length >= 24) {
                const w = (((bin.charCodeAt(16) & 0xFF) << 24)
                         | ((bin.charCodeAt(17) & 0xFF) << 16)
                         | ((bin.charCodeAt(18) & 0xFF) << 8)
                         | (bin.charCodeAt(19) & 0xFF)) >>> 0
                const h = (((bin.charCodeAt(20) & 0xFF) << 24)
                         | ((bin.charCodeAt(21) & 0xFF) << 16)
                         | ((bin.charCodeAt(22) & 0xFF) << 8)
                         | (bin.charCodeAt(23) & 0xFF)) >>> 0
                return { width: w, height: h }
            }
        } catch (e) {
            // Fall through to canvasSize fallback.
        }
        return { width: 0, height: 0 }
    }

    // Returns export payload with HiDPI-accurate viewport coordinates matching the
    // physical pixel dimensions of paintCanvas.toDataURL("image/png").
    function exportData() {
        const url = annotationDataUrl()
        const dims = pngDimensionsFromDataUrl(url)
        let scaleX = 1.0
        let scaleY = 1.0
        if (dims.width > 0 && dims.height > 0 && paintCanvas.width > 0 && paintCanvas.height > 0) {
            scaleX = dims.width / paintCanvas.width
            scaleY = dims.height / paintCanvas.height
        } else if (paintCanvas.canvasSize.width > 0 && paintCanvas.canvasSize.height > 0
                   && paintCanvas.width > 0 && paintCanvas.height > 0) {
            scaleX = paintCanvas.canvasSize.width / paintCanvas.width
            scaleY = paintCanvas.canvasSize.height / paintCanvas.height
        }
        return {
            dataUrl: url,
            viewportX: imageViewportX * scaleX,
            viewportY: imageViewportY * scaleY,
            viewportWidth: imageViewportWidth * scaleX,
            viewportHeight: imageViewportHeight * scaleY,
            canvasSize: Qt.size(
                dims.width > 0 ? dims.width : paintCanvas.canvasSize.width,
                dims.height > 0 ? dims.height : paintCanvas.canvasSize.height
            ),
            hasCrop: hasCrop,
            cropRect: cropRect
        }
    }

    function pushCommand(action) {
        undoStack = undoStack.concat([createSnapshot()])
        redoStack = []
        action()
        syncStepCounter()
        paintCanvas.requestPaint()
        canvasArea.changed()
    }

    function undo() {
        if (textEditing)
            cancelTextInput()
        if (undoStack.length > 0) {
            redoStack = redoStack.concat([createSnapshot()])
            const nextState = undoStack[undoStack.length - 1]
            undoStack = undoStack.slice(0, undoStack.length - 1)
            applySnapshot(nextState)
        }
    }

    function redo() {
        if (textEditing)
            cancelTextInput()
        if (redoStack.length > 0) {
            undoStack = undoStack.concat([createSnapshot()])
            const nextState = redoStack[redoStack.length - 1]
            redoStack = redoStack.slice(0, redoStack.length - 1)
            applySnapshot(nextState)
        }
    }

    function clear() {
        if (annotations.length === 0 && !hasCrop)
            return
        if (textEditing)
            cancelTextInput()
        pushCommand(function() {
            annotations = []
            selectedIndex = -1
            hasCrop = false
            cropNx = 0.0
            cropNy = 0.0
            cropNw = 1.0
            cropNh = 1.0
            stepCounter = 1
        })
    }

    function resetCrop() {
        if (!hasCrop)
            return
        pushCommand(function() {
            hasCrop = false
            cropNx = 0.0
            cropNy = 0.0
            cropNw = 1.0
            cropNh = 1.0
        })
    }

    function deleteSelected() {
        if (selectedIndex < 0 || selectedIndex >= annotations.length)
            return false
        const idx = selectedIndex
        pushCommand(function() {
            const copy = annotations.slice()
            copy.splice(idx, 1)
            annotations = copy
            selectedIndex = -1
        })
        return true
    }

    function reset() {
        annotations = []
        currentPath = []
        undoStack = []
        redoStack = []
        isDrawing = false
        isDraggingSelection = false
        isCropping = false
        selectedIndex = -1
        hasCrop = false
        cropNx = 0.0
        cropNy = 0.0
        cropNw = 1.0
        cropNh = 1.0
        textEditing = false
        inlineTextInput.text = ""
        stepCounter = 1
        paintCanvas.requestPaint()
        canvasArea.changed()
    }

    function commitTextInput() {
        if (!textEditing)
            return
        textEditing = false
        const trimmed = inlineTextInput.text.trim()
        inlineTextInput.text = ""
        if (trimmed.length > 0 && imageViewportWidth > 0 && imageViewportHeight > 0) {
            const nx = textInputNx
            const ny = textInputNy
            const fs = Math.max(14, Math.round(strokeWidth * 5))
            pushCommand(function() {
                const copy = annotations.slice()
                copy.push({
                    type: "text",
                    nx: nx,
                    ny: ny,
                    text: trimmed,
                    color: canvasArea.strokeColor.toString(),
                    fontSize: fs,
                    refWidth: canvasArea.imageViewportWidth
                })
                annotations = copy
            })
        }
    }

    function cancelTextInput() {
        textEditing = false
        inlineTextInput.text = ""
    }

    function pointToSegmentDist(px, py, x1, y1, x2, y2) {
        const dx = x2 - x1
        const dy = y2 - y1
        const lenSq = dx * dx + dy * dy
        if (lenSq <= 0.0001)
            return Math.hypot(px - x1, py - y1)
        const t = Math.max(0, Math.min(1, ((px - x1) * dx + (py - y1) * dy) / lenSq))
        return Math.hypot(px - (x1 + t * dx), py - (y1 + t * dy))
    }

    function annotationBounds(item) {
        if (!item)
            return { x: 0, y: 0, w: 0, h: 0 }
        const sc = itemScale(item)
        if (item.type === "rect" || item.type === "ellipse" || item.type === "blur") {
            return {
                x: fromNormX(item.nx),
                y: fromNormY(item.ny),
                w: fromNormW(item.nw),
                h: fromNormH(item.nh)
            }
        }
        if (item.type === "line" || item.type === "arrow") {
            const x1 = fromNormX(item.nx1)
            const y1 = fromNormY(item.ny1)
            const x2 = fromNormX(item.nx2)
            const y2 = fromNormY(item.ny2)
            const pad = Math.max(6, (item.width || 3.0) * sc)
            return {
                x: Math.min(x1, x2) - pad,
                y: Math.min(y1, y2) - pad,
                w: Math.abs(x2 - x1) + pad * 2,
                h: Math.abs(y2 - y1) + pad * 2
            }
        }
        if (item.type === "path" && item.points && item.points.length > 0) {
            let minX = fromNormX(item.points[0].nx)
            let maxX = minX
            let minY = fromNormY(item.points[0].ny)
            let maxY = minY
            for (let i = 1; i < item.points.length; ++i) {
                const px = fromNormX(item.points[i].nx)
                const py = fromNormY(item.points[i].ny)
                if (px < minX) minX = px
                if (px > maxX) maxX = px
                if (py < minY) minY = py
                if (py > maxY) maxY = py
            }
            const pad = Math.max(6, (item.width || 3.0) * sc * 0.5)
            return { x: minX - pad, y: minY - pad, w: (maxX - minX) + pad * 2, h: (maxY - minY) + pad * 2 }
        }
        if (item.type === "text") {
            const fs = Math.max(10, Math.round((item.fontSize || 16) * sc))
            const tx = fromNormX(item.nx)
            const ty = fromNormY(item.ny)
            const approxW = Math.max(24, (item.text ? item.text.length : 1) * fs * 0.62)
            return { x: tx - 2, y: ty - fs, w: approxW + 4, h: fs * 1.3 }
        }
        if (item.type === "step") {
            const r = Math.max(10, 14 * sc)
            const sx = fromNormX(item.nx)
            const sy = fromNormY(item.ny)
            return { x: sx - r, y: sy - r, w: r * 2, h: r * 2 }
        }
        return { x: 0, y: 0, w: 0, h: 0 }
    }

    function hitTestAnnotation(px, py) {
        for (let i = annotations.length - 1; i >= 0; --i) {
            const item = annotations[i]
            const sc = itemScale(item)
            if (item.type === "step") {
                const r = Math.max(10, 14 * sc) + 5
                if (Math.hypot(px - fromNormX(item.nx), py - fromNormY(item.ny)) <= r)
                    return i
            } else if (item.type === "line" || item.type === "arrow") {
                const tol = Math.max(8, (item.width || 3.0) * sc + 5)
                if (pointToSegmentDist(px, py, fromNormX(item.nx1), fromNormY(item.ny1), fromNormX(item.nx2), fromNormY(item.ny2)) <= tol)
                    return i
            } else if (item.type === "path" && item.points && item.points.length > 1) {
                const tol = Math.max(8, (item.width || 3.0) * sc * 0.6 + 5)
                for (let p = 1; p < item.points.length; ++p) {
                    if (pointToSegmentDist(px, py,
                                           fromNormX(item.points[p - 1].nx), fromNormY(item.points[p - 1].ny),
                                           fromNormX(item.points[p].nx), fromNormY(item.points[p].ny)) <= tol) {
                        return i
                    }
                }
            } else {
                const b = annotationBounds(item)
                if (px >= b.x - 5 && px <= b.x + b.w + 5 && py >= b.y - 5 && py <= b.y + b.h + 5)
                    return i
            }
        }
        return -1
    }

    function translateAnnotation(baseItem, dnx, dny) {
        const moved = JSON.parse(JSON.stringify(baseItem))
        if (moved.type === "line" || moved.type === "arrow") {
            moved.nx1 += dnx
            moved.ny1 += dny
            moved.nx2 += dnx
            moved.ny2 += dny
        } else if (moved.type === "path" && moved.points) {
            for (let i = 0; i < moved.points.length; ++i) {
                moved.points[i].nx += dnx
                moved.points[i].ny += dny
            }
        } else {
            moved.nx += dnx
            moved.ny += dny
        }
        return moved
    }

    readonly property var selectedBounds: (selectedIndex >= 0 && selectedIndex < annotations.length)
        ? annotationBounds(annotations[selectedIndex])
        : { x: 0, y: 0, w: 0, h: 0 }

    Image {
        id: bgImage
        anchors.fill: parent
        source: canvasArea.resolvedImageUrl
        fillMode: Image.PreserveAspectFit
        asynchronous: true
        cache: false
        onStatusChanged: {
            if (status === Image.Ready) {
                if (canvasArea.resolvedImageUrl.length > 0)
                    paintCanvas.loadImage(canvasArea.resolvedImageUrl)
                paintCanvas.requestPaint()
            }
        }
    }

    Canvas {
        id: paintCanvas
        anchors.fill: parent

        onImageLoaded: paintCanvas.requestPaint()

        onPaint: {
            const ctx = getContext("2d")
            if (!ctx) return
            ctx.clearRect(0, 0, width, height)

            // Render existing annotations from normalized coordinates.
            for (let i = 0; i < canvasArea.annotations.length; ++i) {
                const item = canvasArea.annotations[i]
                const sc = canvasArea.itemScale(item)
                const lw = Math.max(1, (item.width || 3.0) * sc)
                ctx.strokeStyle = item.color || "#EF4444"
                ctx.fillStyle = item.fillColor || "transparent"
                ctx.lineWidth = lw
                ctx.lineCap = "round"
                ctx.lineJoin = "round"

                if (item.type === "rect") {
                    const rx = canvasArea.fromNormX(item.nx)
                    const ry = canvasArea.fromNormY(item.ny)
                    const rw = canvasArea.fromNormW(item.nw)
                    const rh = canvasArea.fromNormH(item.nh)
                    ctx.beginPath()
                    ctx.rect(rx, ry, rw, rh)
                    if (item.filled) ctx.fill()
                    ctx.stroke()
                } else if (item.type === "ellipse") {
                    const ex = canvasArea.fromNormX(item.nx)
                    const ey = canvasArea.fromNormY(item.ny)
                    const ew = canvasArea.fromNormW(item.nw)
                    const eh = canvasArea.fromNormH(item.nh)
                    ctx.beginPath()
                    ctx.ellipse(ex, ey, ew, eh)
                    if (item.filled) ctx.fill()
                    ctx.stroke()
                } else if (item.type === "line") {
                    ctx.beginPath()
                    ctx.moveTo(canvasArea.fromNormX(item.nx1), canvasArea.fromNormY(item.ny1))
                    ctx.lineTo(canvasArea.fromNormX(item.nx2), canvasArea.fromNormY(item.ny2))
                    ctx.stroke()
                } else if (item.type === "arrow") {
                    drawArrow(ctx,
                              canvasArea.fromNormX(item.nx1), canvasArea.fromNormY(item.ny1),
                              canvasArea.fromNormX(item.nx2), canvasArea.fromNormY(item.ny2),
                              item.color, lw)
                } else if (item.type === "path") {
                    if (item.points && item.points.length > 1) {
                        ctx.beginPath()
                        ctx.moveTo(canvasArea.fromNormX(item.points[0].nx), canvasArea.fromNormY(item.points[0].ny))
                        for (let p = 1; p < item.points.length; ++p) {
                            ctx.lineTo(canvasArea.fromNormX(item.points[p].nx), canvasArea.fromNormY(item.points[p].ny))
                        }
                        ctx.stroke()
                    }
                } else if (item.type === "text") {
                    const fs = Math.max(10, Math.round((item.fontSize || 16) * sc))
                    ctx.save()
                    ctx.fillStyle = item.color
                    ctx.font = "bold " + fs + "px sans-serif"
                    ctx.fillText(item.text, canvasArea.fromNormX(item.nx), canvasArea.fromNormY(item.ny))
                    ctx.restore()
                } else if (item.type === "blur") {
                    drawPixelatedRegion(ctx,
                                        canvasArea.fromNormX(item.nx),
                                        canvasArea.fromNormY(item.ny),
                                        canvasArea.fromNormW(item.nw),
                                        canvasArea.fromNormH(item.nh))
                } else if (item.type === "step") {
                    const sx = canvasArea.fromNormX(item.nx)
                    const sy = canvasArea.fromNormY(item.ny)
                    const radius = Math.max(10, 14 * sc)
                    ctx.save()
                    ctx.fillStyle = item.color
                    ctx.beginPath()
                    ctx.arc(sx, sy, radius, 0, Math.PI * 2)
                    ctx.fill()
                    if (canvasArea.isLightColor(item.color)) {
                        ctx.strokeStyle = "rgba(0, 0, 0, 0.35)"
                        ctx.lineWidth = 1.5
                        ctx.stroke()
                    }

                    ctx.fillStyle = canvasArea.contrastTextColor(item.color)
                    ctx.font = "bold " + Math.max(10, Math.round(12 * sc)) + "px sans-serif"
                    ctx.textAlign = "center"
                    ctx.textBaseline = "middle"
                    ctx.fillText("" + item.number, sx, sy)
                    ctx.restore()
                }
            }

            // Render active drawing preview
            if (canvasArea.isDrawing) {
                ctx.strokeStyle = canvasArea.currentTool === 3
                    ? RoPalette.alpha(canvasArea.strokeColor, 0.35)
                    : canvasArea.strokeColor
                ctx.lineWidth = canvasArea.currentTool === 3 ? 16 : canvasArea.strokeWidth
                ctx.lineCap = "round"
                ctx.lineJoin = "round"

                if (canvasArea.currentTool === 2 || canvasArea.currentTool === 3) {
                    if (canvasArea.currentPath.length > 1) {
                        ctx.beginPath()
                        ctx.moveTo(canvasArea.fromNormX(canvasArea.currentPath[0].nx),
                                   canvasArea.fromNormY(canvasArea.currentPath[0].ny))
                        for (let k = 1; k < canvasArea.currentPath.length; ++k) {
                            ctx.lineTo(canvasArea.fromNormX(canvasArea.currentPath[k].nx),
                                       canvasArea.fromNormY(canvasArea.currentPath[k].ny))
                        }
                        ctx.stroke()
                    }
                } else if (canvasArea.currentTool === 4) {
                    ctx.beginPath()
                    ctx.moveTo(canvasArea.startPoint.x, canvasArea.startPoint.y)
                    ctx.lineTo(canvasArea.endPoint.x, canvasArea.endPoint.y)
                    ctx.stroke()
                } else if (canvasArea.currentTool === 5) {
                    drawArrow(ctx, canvasArea.startPoint.x, canvasArea.startPoint.y,
                              canvasArea.endPoint.x, canvasArea.endPoint.y,
                              canvasArea.strokeColor, canvasArea.strokeWidth)
                } else if (canvasArea.currentTool === 6) {
                    const rx = Math.min(canvasArea.startPoint.x, canvasArea.endPoint.x)
                    const ry = Math.min(canvasArea.startPoint.y, canvasArea.endPoint.y)
                    const rw = Math.abs(canvasArea.endPoint.x - canvasArea.startPoint.x)
                    const rh = Math.abs(canvasArea.endPoint.y - canvasArea.startPoint.y)
                    ctx.strokeRect(rx, ry, rw, rh)
                } else if (canvasArea.currentTool === 7) {
                    const ex = Math.min(canvasArea.startPoint.x, canvasArea.endPoint.x)
                    const ey = Math.min(canvasArea.startPoint.y, canvasArea.endPoint.y)
                    const ew = Math.abs(canvasArea.endPoint.x - canvasArea.startPoint.x)
                    const eh = Math.abs(canvasArea.endPoint.y - canvasArea.startPoint.y)
                    ctx.beginPath()
                    ctx.ellipse(ex, ey, ew, eh)
                    ctx.stroke()
                } else if (canvasArea.currentTool === 9) {
                    const bx = Math.min(canvasArea.startPoint.x, canvasArea.endPoint.x)
                    const by = Math.min(canvasArea.startPoint.y, canvasArea.endPoint.y)
                    const bw = Math.abs(canvasArea.endPoint.x - canvasArea.startPoint.x)
                    const bh = Math.abs(canvasArea.endPoint.y - canvasArea.startPoint.y)
                    ctx.fillStyle = "rgba(30, 41, 59, 0.88)"
                    ctx.fillRect(bx, by, bw, bh)
                    ctx.strokeStyle = "#94A3B8"
                    ctx.lineWidth = 1
                    ctx.strokeRect(bx, by, bw, bh)
                }
            }
        }

        function drawPixelatedRegion(ctx, bx, by, bw, bh) {
            const ix = Math.max(0, Math.floor(bx))
            const iy = Math.max(0, Math.floor(by))
            const iw = Math.max(0, Math.min(Math.ceil(paintCanvas.width - ix), Math.ceil(bw)))
            const ih = Math.max(0, Math.min(Math.ceil(paintCanvas.height - iy), Math.ceil(bh)))
            if (iw <= 0 || ih <= 0)
                return

            const blockSize = Math.max(8, Math.min(18, Math.round(Math.min(iw, ih) / 6)))
            let didPixelate = false
            const url = canvasArea.resolvedImageUrl

            if (url.length > 0 && paintCanvas.isImageLoaded(url)
                    && canvasArea.imageViewportWidth > 0 && canvasArea.imageViewportHeight > 0) {
                ctx.save()
                try {
                    ctx.beginPath()
                    ctx.rect(ix, iy, iw, ih)
                    ctx.clip()
                    ctx.drawImage(url,
                                  canvasArea.imageViewportX,
                                  canvasArea.imageViewportY,
                                  canvasArea.imageViewportWidth,
                                  canvasArea.imageViewportHeight)
                    const imgData = ctx.getImageData(ix, iy, iw, ih)
                    if (imgData && imgData.data && imgData.width > 0 && imgData.height > 0) {
                        const data = imgData.data
                        const sx = imgData.width / iw
                        const sy = imgData.height / ih
                        let hasPixels = false
                        for (let cy = 0; cy < ih; cy += blockSize) {
                            const cellH = Math.min(blockSize, ih - cy)
                            const pyStart = Math.floor(cy * sy)
                            const pyEnd = Math.min(imgData.height, Math.max(pyStart + 1, Math.floor((cy + cellH) * sy)))
                            for (let cx = 0; cx < iw; cx += blockSize) {
                                const cellW = Math.min(blockSize, iw - cx)
                                const pxStart = Math.floor(cx * sx)
                                const pxEnd = Math.min(imgData.width, Math.max(pxStart + 1, Math.floor((cx + cellW) * sx)))
                                let rSum = 0
                                let gSum = 0
                                let bSum = 0
                                let aSum = 0
                                let count = 0
                                for (let py = pyStart; py < pyEnd; ++py) {
                                    const rowOff = py * imgData.width * 4
                                    for (let px = pxStart; px < pxEnd; ++px) {
                                        const off = rowOff + px * 4
                                        rSum += data[off]
                                        gSum += data[off + 1]
                                        bSum += data[off + 2]
                                        aSum += data[off + 3]
                                        ++count
                                    }
                                }
                                if (count > 0 && aSum > 0) {
                                    hasPixels = true
                                    ctx.fillStyle = "rgb("
                                        + Math.round(rSum / count) + ","
                                        + Math.round(gSum / count) + ","
                                        + Math.round(bSum / count) + ")"
                                    ctx.fillRect(ix + cx, iy + cy, cellW + 0.5, cellH + 0.5)
                                }
                            }
                        }
                        didPixelate = hasPixels
                    }
                } catch (e) {
                    didPixelate = false
                }
                ctx.restore()
            }

            if (!didPixelate) {
                // Opaque high-contrast mosaic redaction fallback (never translucent).
                ctx.save()
                ctx.fillStyle = "rgba(30, 41, 59, 0.98)"
                ctx.fillRect(ix, iy, iw, ih)
                const tile = Math.max(8, blockSize)
                for (let ty = 0; ty < ih; ty += tile) {
                    const th = Math.min(tile, ih - ty)
                    for (let tx = 0; tx < iw; tx += tile) {
                        const tw = Math.min(tile, iw - tx)
                        const even = ((Math.floor(tx / tile) + Math.floor(ty / tile)) % 2 === 0)
                        ctx.fillStyle = even ? "rgba(30, 41, 59, 0.98)" : "rgba(51, 65, 85, 0.98)"
                        ctx.fillRect(ix + tx, iy + ty, tw, th)
                    }
                }
                ctx.strokeStyle = "#475569"
                ctx.lineWidth = 1
                ctx.strokeRect(ix + 0.5, iy + 0.5, Math.max(0, iw - 1), Math.max(0, ih - 1))
                ctx.restore()
            }
        }

        function drawArrow(ctx, x1, y1, x2, y2, color, width) {
            const headLen = Math.max(12, width * 3.5)
            const angle = Math.atan2(y2 - y1, x2 - x1)

            ctx.strokeStyle = color
            ctx.fillStyle = color
            ctx.lineWidth = width
            ctx.beginPath()
            ctx.moveTo(x1, y1)
            ctx.lineTo(x2, y2)
            ctx.stroke()

            ctx.beginPath()
            ctx.moveTo(x2, y2)
            ctx.lineTo(x2 - headLen * Math.cos(angle - Math.PI / 7), y2 - headLen * Math.sin(angle - Math.PI / 7))
            ctx.lineTo(x2 - headLen * Math.cos(angle + Math.PI / 7), y2 - headLen * Math.sin(angle + Math.PI / 7))
            ctx.closePath()
            ctx.fill()
        }
    }

    // Non-destructive selection highlight overlay (kept outside paintCanvas so it never exports).
    Rectangle {
        id: selectionOverlay
        visible: canvasArea.selectedIndex >= 0 && canvasArea.selectedIndex < canvasArea.annotations.length
        z: 20
        x: canvasArea.selectedBounds.x - 4
        y: canvasArea.selectedBounds.y - 4
        width: Math.max(12, canvasArea.selectedBounds.w + 8)
        height: Math.max(12, canvasArea.selectedBounds.h + 8)
        color: "transparent"
        border.color: RoPalette.accent
        border.width: 1.5
        radius: 3

        Repeater {
            model: 4
            Rectangle {
                required property int index
                width: 7
                height: 7
                radius: 2
                color: RoPalette.card
                border.color: RoPalette.accent
                border.width: 1.5
                x: (index % 2 === 0 ? -3 : selectionOverlay.width - 4)
                y: (index < 2 ? -3 : selectionOverlay.height - 4)
            }
        }
    }

    // Crop preview & committed crop overlay (kept outside paintCanvas).
    Item {
        id: cropOverlay
        z: 25
        visible: canvasArea.isCropping || canvasArea.hasCrop
        x: canvasArea.imageViewportX
        y: canvasArea.imageViewportY
        width: canvasArea.imageViewportWidth
        height: canvasArea.imageViewportHeight

        readonly property real activeNx: canvasArea.isCropping ? canvasArea.cropPreviewNx : canvasArea.cropNx
        readonly property real activeNy: canvasArea.isCropping ? canvasArea.cropPreviewNy : canvasArea.cropNy
        readonly property real activeNw: canvasArea.isCropping ? canvasArea.cropPreviewNw : canvasArea.cropNw
        readonly property real activeNh: canvasArea.isCropping ? canvasArea.cropPreviewNh : canvasArea.cropNh
        readonly property real cx: activeNx * width
        readonly property real cy: activeNy * height
        readonly property real cw: activeNw * width
        readonly property real ch: activeNh * height

        Rectangle { x: 0; y: 0; width: parent.width; height: Math.max(0, cropOverlay.cy); color: Qt.rgba(0, 0, 0, 0.58) }
        Rectangle { x: 0; y: cropOverlay.cy + cropOverlay.ch; width: parent.width; height: Math.max(0, parent.height - (cropOverlay.cy + cropOverlay.ch)); color: Qt.rgba(0, 0, 0, 0.58) }
        Rectangle { x: 0; y: cropOverlay.cy; width: Math.max(0, cropOverlay.cx); height: Math.max(0, cropOverlay.ch); color: Qt.rgba(0, 0, 0, 0.58) }
        Rectangle { x: cropOverlay.cx + cropOverlay.cw; y: cropOverlay.cy; width: Math.max(0, parent.width - (cropOverlay.cx + cropOverlay.cw)); height: Math.max(0, cropOverlay.ch); color: Qt.rgba(0, 0, 0, 0.58) }

        Rectangle {
            x: cropOverlay.cx
            y: cropOverlay.cy
            width: cropOverlay.cw
            height: cropOverlay.ch
            color: "transparent"
            border.color: RoPalette.accent
            border.width: 2
        }

        Rectangle {
            visible: canvasArea.hasCrop && !canvasArea.isCropping
            x: Math.max(6, Math.min(parent.width - width - 6, cropOverlay.cx + cropOverlay.cw - width))
            y: Math.max(6, cropOverlay.cy - height - 6)
            width: resetCropText.implicitWidth + 16
            height: 24
            radius: 6
            color: RoPalette.card
            border.color: RoPalette.border
            border.width: 1
            Text {
                id: resetCropText
                anchors.centerIn: parent
                text: qsTr("Reset crop")
                color: RoPalette.text
                font.pixelSize: 11
                font.weight: Font.DemiBold
            }
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: canvasArea.resetCrop()
            }
        }
    }

    MouseArea {
        id: canvasMouseArea
        anchors.fill: parent
        cursorShape: {
            if (canvasArea.currentTool === 0)
                return canvasArea.isDraggingSelection ? Qt.ClosedHandCursor : Qt.ArrowCursor
            if (canvasArea.currentTool === 8)
                return Qt.IBeamCursor
            return Qt.CrossCursor
        }

        onPressed: function(mouse) {
            if (canvasArea.textEditing) {
                canvasArea.commitTextInput()
                if (canvasArea.currentTool !== 8)
                    return
            }

            // Tool 0: Select & drag to move
            if (canvasArea.currentTool === 0) {
                const hit = canvasArea.hitTestAnnotation(mouse.x, mouse.y)
                canvasArea.selectedIndex = hit
                if (hit >= 0) {
                    canvasArea.isDraggingSelection = true
                    canvasArea.dragStartPoint = Qt.point(mouse.x, mouse.y)
                    canvasArea.dragSnapshot = canvasArea.createSnapshot()
                    canvasArea.dragMoved = false
                }
                paintCanvas.requestPaint()
                return
            }

            // Tool 1: Crop rectangle
            if (canvasArea.currentTool === 1) {
                if (canvasArea.imageViewportWidth <= 0 || canvasArea.imageViewportHeight <= 0)
                    return
                const clampedX = Math.max(canvasArea.imageViewportX, Math.min(canvasArea.imageViewportX + canvasArea.imageViewportWidth, mouse.x))
                const clampedY = Math.max(canvasArea.imageViewportY, Math.min(canvasArea.imageViewportY + canvasArea.imageViewportHeight, mouse.y))
                canvasArea.startPoint = Qt.point(clampedX, clampedY)
                canvasArea.endPoint = Qt.point(clampedX, clampedY)
                canvasArea.cropPreviewNx = canvasArea.toNormX(clampedX)
                canvasArea.cropPreviewNy = canvasArea.toNormY(clampedY)
                canvasArea.cropPreviewNw = 0
                canvasArea.cropPreviewNh = 0
                canvasArea.isCropping = true
                return
            }

            // Tool 8: Inline Text input
            if (canvasArea.currentTool === 8) {
                canvasArea.textInputX = mouse.x
                canvasArea.textInputY = mouse.y
                canvasArea.textInputNx = canvasArea.toNormX(mouse.x)
                canvasArea.textInputNy = canvasArea.toNormY(mouse.y)
                inlineTextInput.text = ""
                canvasArea.textEditing = true
                inlineTextInput.forceActiveFocus()
                return
            }

            canvasArea.startPoint = Qt.point(mouse.x, mouse.y)
            canvasArea.endPoint = Qt.point(mouse.x, mouse.y)
            canvasArea.isDrawing = true

            if (canvasArea.currentTool === 2 || canvasArea.currentTool === 3) {
                canvasArea.currentPath = [{ nx: canvasArea.toNormX(mouse.x), ny: canvasArea.toNormY(mouse.y) }]
            } else if (canvasArea.currentTool === 10) {
                const nx = canvasArea.toNormX(mouse.x)
                const ny = canvasArea.toNormY(mouse.y)
                const num = canvasArea.stepCounter
                canvasArea.pushCommand(function() {
                    const copy = canvasArea.annotations.slice()
                    copy.push({
                        type: "step",
                        nx: nx,
                        ny: ny,
                        color: canvasArea.strokeColor.toString(),
                        number: num,
                        refWidth: canvasArea.imageViewportWidth
                    })
                    canvasArea.annotations = copy
                })
                canvasArea.isDrawing = false
            }
            paintCanvas.requestPaint()
        }

        onPositionChanged: function(mouse) {
            if (canvasArea.currentTool === 0 && canvasArea.isDraggingSelection && canvasArea.selectedIndex >= 0 && canvasArea.dragSnapshot) {
                if (canvasArea.imageViewportWidth <= 0 || canvasArea.imageViewportHeight <= 0)
                    return
                const dnx = (mouse.x - canvasArea.dragStartPoint.x) / canvasArea.imageViewportWidth
                const dny = (mouse.y - canvasArea.dragStartPoint.y) / canvasArea.imageViewportHeight
                if (Math.abs(dnx) > 0.0001 || Math.abs(dny) > 0.0001) {
                    const copy = canvasArea.annotations.slice()
                    copy[canvasArea.selectedIndex] = canvasArea.translateAnnotation(
                        canvasArea.dragSnapshot.annotations[canvasArea.selectedIndex], dnx, dny)
                    canvasArea.annotations = copy
                    canvasArea.dragMoved = true
                    paintCanvas.requestPaint()
                }
                return
            }

            if (canvasArea.currentTool === 1 && canvasArea.isCropping) {
                const clampedX = Math.max(canvasArea.imageViewportX, Math.min(canvasArea.imageViewportX + canvasArea.imageViewportWidth, mouse.x))
                const clampedY = Math.max(canvasArea.imageViewportY, Math.min(canvasArea.imageViewportY + canvasArea.imageViewportHeight, mouse.y))
                canvasArea.endPoint = Qt.point(clampedX, clampedY)
                const x1 = Math.min(canvasArea.startPoint.x, clampedX)
                const y1 = Math.min(canvasArea.startPoint.y, clampedY)
                const w = Math.abs(clampedX - canvasArea.startPoint.x)
                const h = Math.abs(clampedY - canvasArea.startPoint.y)
                canvasArea.cropPreviewNx = canvasArea.toNormX(x1)
                canvasArea.cropPreviewNy = canvasArea.toNormY(y1)
                canvasArea.cropPreviewNw = canvasArea.toNormW(w)
                canvasArea.cropPreviewNh = canvasArea.toNormH(h)
                return
            }

            if (!canvasArea.isDrawing)
                return
            canvasArea.endPoint = Qt.point(mouse.x, mouse.y)

            if (canvasArea.currentTool === 2 || canvasArea.currentTool === 3) {
                canvasArea.currentPath.push({ nx: canvasArea.toNormX(mouse.x), ny: canvasArea.toNormY(mouse.y) })
            }
            paintCanvas.requestPaint()
        }

        onReleased: function(mouse) {
            if (canvasArea.currentTool === 0 && canvasArea.isDraggingSelection) {
                canvasArea.isDraggingSelection = false
                if (canvasArea.dragMoved && canvasArea.dragSnapshot) {
                    canvasArea.undoStack = canvasArea.undoStack.concat([canvasArea.dragSnapshot])
                    canvasArea.redoStack = []
                    canvasArea.changed()
                }
                canvasArea.dragSnapshot = null
                canvasArea.dragMoved = false
                paintCanvas.requestPaint()
                return
            }

            if (canvasArea.currentTool === 1 && canvasArea.isCropping) {
                canvasArea.isCropping = false
                const pw = canvasArea.fromNormW(canvasArea.cropPreviewNw)
                const ph = canvasArea.fromNormH(canvasArea.cropPreviewNh)
                if (pw > 8 && ph > 8) {
                    const nx = canvasArea.cropPreviewNx
                    const ny = canvasArea.cropPreviewNy
                    const nw = canvasArea.cropPreviewNw
                    const nh = canvasArea.cropPreviewNh
                    canvasArea.pushCommand(function() {
                        canvasArea.cropNx = nx
                        canvasArea.cropNy = ny
                        canvasArea.cropNw = nw
                        canvasArea.cropNh = nh
                        canvasArea.hasCrop = true
                    })
                }
                return
            }

            if (!canvasArea.isDrawing)
                return
            canvasArea.isDrawing = false
            canvasArea.endPoint = Qt.point(mouse.x, mouse.y)

            if (canvasArea.currentTool === 2 || canvasArea.currentTool === 3) {
                if (canvasArea.currentPath.length > 1) {
                    const pts = JSON.parse(JSON.stringify(canvasArea.currentPath))
                    const isHigh = canvasArea.currentTool === 3
                    canvasArea.pushCommand(function() {
                        const copy = canvasArea.annotations.slice()
                        copy.push({
                            type: "path",
                            points: pts,
                            color: isHigh ? RoPalette.alpha(canvasArea.strokeColor, 0.35).toString() : canvasArea.strokeColor.toString(),
                            width: isHigh ? 16 : canvasArea.strokeWidth,
                            refWidth: canvasArea.imageViewportWidth
                        })
                        canvasArea.annotations = copy
                    })
                }
                canvasArea.currentPath = []
            } else if (canvasArea.currentTool === 4) {
                const nx1 = canvasArea.toNormX(canvasArea.startPoint.x)
                const ny1 = canvasArea.toNormY(canvasArea.startPoint.y)
                const nx2 = canvasArea.toNormX(canvasArea.endPoint.x)
                const ny2 = canvasArea.toNormY(canvasArea.endPoint.y)
                if (Math.hypot(canvasArea.endPoint.x - canvasArea.startPoint.x, canvasArea.endPoint.y - canvasArea.startPoint.y) > 2) {
                    canvasArea.pushCommand(function() {
                        const copy = canvasArea.annotations.slice()
                        copy.push({
                            type: "line",
                            nx1: nx1, ny1: ny1, nx2: nx2, ny2: ny2,
                            color: canvasArea.strokeColor.toString(),
                            width: canvasArea.strokeWidth,
                            refWidth: canvasArea.imageViewportWidth
                        })
                        canvasArea.annotations = copy
                    })
                }
            } else if (canvasArea.currentTool === 5) {
                const nx1 = canvasArea.toNormX(canvasArea.startPoint.x)
                const ny1 = canvasArea.toNormY(canvasArea.startPoint.y)
                const nx2 = canvasArea.toNormX(canvasArea.endPoint.x)
                const ny2 = canvasArea.toNormY(canvasArea.endPoint.y)
                if (Math.hypot(canvasArea.endPoint.x - canvasArea.startPoint.x, canvasArea.endPoint.y - canvasArea.startPoint.y) > 2) {
                    canvasArea.pushCommand(function() {
                        const copy = canvasArea.annotations.slice()
                        copy.push({
                            type: "arrow",
                            nx1: nx1, ny1: ny1, nx2: nx2, ny2: ny2,
                            color: canvasArea.strokeColor.toString(),
                            width: canvasArea.strokeWidth,
                            refWidth: canvasArea.imageViewportWidth
                        })
                        canvasArea.annotations = copy
                    })
                }
            } else if (canvasArea.currentTool === 6) {
                const rx = Math.min(canvasArea.startPoint.x, canvasArea.endPoint.x)
                const ry = Math.min(canvasArea.startPoint.y, canvasArea.endPoint.y)
                const rw = Math.abs(canvasArea.endPoint.x - canvasArea.startPoint.x)
                const rh = Math.abs(canvasArea.endPoint.y - canvasArea.startPoint.y)
                if (rw > 3 && rh > 3) {
                    const nx = canvasArea.toNormX(rx)
                    const ny = canvasArea.toNormY(ry)
                    const nw = canvasArea.toNormW(rw)
                    const nh = canvasArea.toNormH(rh)
                    canvasArea.pushCommand(function() {
                        const copy = canvasArea.annotations.slice()
                        copy.push({
                            type: "rect",
                            nx: nx, ny: ny, nw: nw, nh: nh,
                            color: canvasArea.strokeColor.toString(),
                            width: canvasArea.strokeWidth,
                            refWidth: canvasArea.imageViewportWidth
                        })
                        canvasArea.annotations = copy
                    })
                }
            } else if (canvasArea.currentTool === 7) {
                const ex = Math.min(canvasArea.startPoint.x, canvasArea.endPoint.x)
                const ey = Math.min(canvasArea.startPoint.y, canvasArea.endPoint.y)
                const ew = Math.abs(canvasArea.endPoint.x - canvasArea.startPoint.x)
                const eh = Math.abs(canvasArea.endPoint.y - canvasArea.startPoint.y)
                if (ew > 3 && eh > 3) {
                    const nx = canvasArea.toNormX(ex)
                    const ny = canvasArea.toNormY(ey)
                    const nw = canvasArea.toNormW(ew)
                    const nh = canvasArea.toNormH(eh)
                    canvasArea.pushCommand(function() {
                        const copy = canvasArea.annotations.slice()
                        copy.push({
                            type: "ellipse",
                            nx: nx, ny: ny, nw: nw, nh: nh,
                            color: canvasArea.strokeColor.toString(),
                            width: canvasArea.strokeWidth,
                            refWidth: canvasArea.imageViewportWidth
                        })
                        canvasArea.annotations = copy
                    })
                }
            } else if (canvasArea.currentTool === 9) {
                const bx = Math.min(canvasArea.startPoint.x, canvasArea.endPoint.x)
                const by = Math.min(canvasArea.startPoint.y, canvasArea.endPoint.y)
                const bw = Math.abs(canvasArea.endPoint.x - canvasArea.startPoint.x)
                const bh = Math.abs(canvasArea.endPoint.y - canvasArea.startPoint.y)
                if (bw > 3 && bh > 3) {
                    const nx = canvasArea.toNormX(bx)
                    const ny = canvasArea.toNormY(by)
                    const nw = canvasArea.toNormW(bw)
                    const nh = canvasArea.toNormH(bh)
                    canvasArea.pushCommand(function() {
                        const copy = canvasArea.annotations.slice()
                        copy.push({
                            type: "blur",
                            nx: nx, ny: ny, nw: nw, nh: nh
                        })
                        canvasArea.annotations = copy
                    })
                }
            }

            paintCanvas.requestPaint()
        }
    }

    // Inline Text input overlay for Tool 8 (commits on Enter or focus loss).
    Rectangle {
        id: textInputContainer
        visible: canvasArea.textEditing
        z: 50
        x: Math.max(4, Math.min(canvasArea.width - width - 4, canvasArea.textInputX))
        y: Math.max(4, Math.min(canvasArea.height - height - 4, canvasArea.textInputY - height / 2))
        width: Math.max(150, Math.min(canvasArea.width - 16, inlineTextInput.contentWidth + 24))
        height: Math.max(32, inlineTextInput.contentHeight + 12)
        radius: 6
        color: canvasArea.isLightColor(canvasArea.strokeColor) ? Qt.rgba(0.11, 0.12, 0.15, 0.94) : Qt.rgba(1, 1, 1, 0.94)
        border.color: canvasArea.strokeColor
        border.width: 1.5

        TextInput {
            id: inlineTextInput
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            verticalAlignment: TextInput.AlignVCenter
            color: canvasArea.strokeColor
            font.pixelSize: Math.max(14, Math.round(canvasArea.strokeWidth * 5))
            font.bold: true
            clip: true
            selectByMouse: true
            Accessible.name: qsTr("Annotation text input")
            Keys.onReturnPressed: canvasArea.commitTextInput()
            Keys.onEnterPressed: canvasArea.commitTextInput()
            Keys.onEscapePressed: canvasArea.cancelTextInput()
            onActiveFocusChanged: {
                if (!activeFocus && canvasArea.textEditing) {
                    canvasArea.commitTextInput()
                }
            }
        }
    }
}
