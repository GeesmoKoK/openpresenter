import QtQuick
import QtQuick.Controls
import OpenPresenter

// Editor canvas (SPEC §3.2.1): slide at zoom with rulers, object boxes, handles, snapping and
// on-canvas rich text editing. All edits go through EditorOps.
Rectangle {
    id: canvas
    objectName: "editorCanvas"
    color: Theme.window
    clip: true
    property real zoom: 0.5
    property bool autoFit: true
    property bool rulers: true
    property int editing: -1                       // element whose TextEdit is open
    readonly property size slide: EditorOps.slideSize
    readonly property real ruler: rulers ? 18 : 0
    signal contextMenuRequested(real x, real y)

    function fit() { autoFit = true; zoom = Math.max(0.05, Math.min((flick.width - 60) / slide.width, (flick.height - 60) / slide.height)) }
    function setZoom(z) { autoFit = false; zoom = Math.max(0.05, Math.min(4, z)) }
    function startEditing(i) {
        const e = EditorOps.elements[i]
        if (!e || e.locked) return
        EditorOps.selection = [i]
        editing = i
    }
    property Item textItem: null     // the text being edited
    function resumeText() { if (editing >= 0 && textItem) textItem.forceActiveFocus() }
    function stopEditing() { if (editing >= 0) { EditorOps.endText(true); editing = -1 } }
    // EditorOps.elements entries are live references to the C++ map: gestures need a frozen copy
    function frozen(i) { const e = EditorOps.elements[i]; return { x: e.x, y: e.y, w: e.w, h: e.h, rotation: e.rotation, locked: e.locked, aspectLock: e.aspectLock } }
    onWidthChanged: if (autoFit) Qt.callLater(fit)
    onHeightChanged: if (autoFit) Qt.callLater(fit)
    onSlideChanged: if (autoFit) Qt.callLater(fit)

    Connections {
        target: EditorOps
        function onElementsChanged() { canvas.sync() }
        function onEditingChanged() { if (EditorOps.editingIndex < 0) canvas.editing = -1 }
        function onTargetChanged() { canvas.editing = -1 }
    }
    ListModel { id: elems }
    function sync() {
        const L = EditorOps.elements
        const row = (e) => ({ ex: e.x, ey: e.y, ew: e.w, eh: e.h, erot: e.rotation, ename: e.name, elocked: e.locked,
                              ehidden: e.hidden, ekind: e.kind, eoverflow: e.overflow, easpect: e.aspectLock })
        if (elems.count !== L.length) { elems.clear(); for (let i = 0; i < L.length; ++i) elems.append(row(L[i])) }
        else for (let i = 0; i < L.length; ++i) elems.set(i, row(L[i]))
    }
    Component.onCompleted: sync()

    // ------------------------------------------------------------------ snapping
    property var snapX: null   // slide-unit positions of the active guide lines (null = none)
    property var snapY: null
    // the upright box around a turned object
    function outer(e) {
        const a = (e.rotation || 0) * Math.PI / 180, c = Math.abs(Math.cos(a)), s = Math.abs(Math.sin(a))
        const w = e.w * c + e.h * s, h = e.w * s + e.h * c
        return { x: e.x + (e.w - w) / 2, y: e.y + (e.h - h) / 2, w: w, h: h }
    }
    // does an upright rectangle touch the object as it is seen? Two rectangles are apart when they are in the directions of one of them
    function touches(e, x0, y0, x1, y1) {
        const o = outer(e)
        if (o.x >= x1 || o.x + o.w <= x0 || o.y >= y1 || o.y + o.h <= y0) return false
        const a = (e.rotation || 0) * Math.PI / 180, c = Math.cos(a), s = Math.sin(a)
        const dx = (x0 + x1) / 2 - e.x - e.w / 2, dy = (y0 + y1) / 2 - e.y - e.h / 2, w = x1 - x0, h = y1 - y0
        return Math.abs(dx * c + dy * s) < (e.w + w * Math.abs(c) + h * Math.abs(s)) / 2
            && Math.abs(dy * c - dx * s) < (e.h + w * Math.abs(s) + h * Math.abs(c)) / 2
    }
    function snapTargets(skip) {
        const xs = [0, slide.width / 2, slide.width], ys = [0, slide.height / 2, slide.height]
        const g = EditorOps.props["slide.guides"] || []
        for (const gd of g) (gd.vertical ? xs : ys).push(gd.location)
        const L = EditorOps.elements
        for (let i = 0; i < L.length; ++i) {
            if (skip.indexOf(i) >= 0 || L[i].hidden) continue
            const b = outer(L[i])
            xs.push(b.x, b.x + b.w / 2, b.x + b.w)
            ys.push(b.y, b.y + b.h / 2, b.y + b.h)
        }
        return { xs: xs, ys: ys }
    }
    // best offset that brings one of `mine` onto a target, within the threshold
    function snapAxis(mine, targets) {
        const th = 6 / zoom
        let best = null
        for (const m of mine) for (const t of targets) {
            const d = t - m
            if (Math.abs(d) <= th && (best === null || Math.abs(d) < Math.abs(best.d))) best = { d: d, at: t }
        }
        return best
    }

    // ------------------------------------------------------------------ rulers
    Canvas {
        id: hRuler
        visible: canvas.rulers
        x: canvas.ruler; width: parent.width - canvas.ruler; height: canvas.ruler
        property real origin: page.mapToItem(hRuler, 0, 0).x
        onOriginChanged: requestPaint()
        onWidthChanged: requestPaint()
        Connections { target: canvas; function onZoomChanged() { hRuler.requestPaint() } }
        onPaint: canvas.paintRuler(getContext("2d"), width, height, origin, true)
    }
    Canvas {
        id: vRuler
        visible: canvas.rulers
        y: canvas.ruler; width: canvas.ruler; height: parent.height - canvas.ruler
        property real origin: page.mapToItem(vRuler, 0, 0).y
        onOriginChanged: requestPaint()
        onHeightChanged: requestPaint()
        Connections { target: canvas; function onZoomChanged() { vRuler.requestPaint() } }
        onPaint: canvas.paintRuler(getContext("2d"), width, height, origin, false)
    }
    function paintRuler(ctx, w, h, origin, horiz) {
        ctx.reset()
        ctx.fillStyle = Theme.toolbar; ctx.fillRect(0, 0, w, h)
        ctx.strokeStyle = Theme.textDisabled; ctx.fillStyle = Theme.textDim
        ctx.font = "9px sans-serif"
        const step = zoom > 0.6 ? 50 : zoom > 0.25 ? 100 : 200
        const len = horiz ? w : h
        ctx.beginPath()
        for (let u = Math.floor(-origin / zoom / step) * step; origin + u * zoom < len; u += step) {
            const p = Math.round(origin + u * zoom) + 0.5
            const major = u % (step * 2) === 0
            if (horiz) { ctx.moveTo(p, major ? 4 : 11); ctx.lineTo(p, h) } else { ctx.moveTo(major ? 4 : 11, p); ctx.lineTo(w, p) }
            if (major) {
                if (horiz) ctx.fillText(u, p + 2, 9)
                else { ctx.save(); ctx.translate(9, p - 2); ctx.rotate(-Math.PI / 2); ctx.fillText(u, 0, 0); ctx.restore() }
            }
        }
        ctx.stroke()
    }
    // click on a ruler adds a guide at that position
    MouseArea {
        anchors.fill: hRuler; enabled: canvas.rulers
        onDoubleClicked: (m) => EditorOps.addGuide(true, Math.round((m.x - hRuler.origin) / canvas.zoom))
    }
    MouseArea {
        anchors.fill: vRuler; enabled: canvas.rulers
        onDoubleClicked: (m) => EditorOps.addGuide(false, Math.round((m.y - vRuler.origin) / canvas.zoom))
    }

    Flickable {
        id: flick
        x: canvas.ruler; y: canvas.ruler
        width: parent.width - canvas.ruler; height: parent.height - canvas.ruler
        contentWidth: Math.max(width, page.width + 60)
        contentHeight: Math.max(height, page.height + 60)
        clip: true
        interactive: false
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.horizontal: ScrollBar { policy: page.width + 60 > flick.width ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded }
        ScrollBar.vertical: ScrollBar { policy: page.height + 60 > flick.height ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded }
        onContentXChanged: { hRuler.origin = page.mapToItem(hRuler, 0, 0).x }
        onContentYChanged: { vRuler.origin = page.mapToItem(vRuler, 0, 0).y }

        // background: deselect + marquee selection
        MouseArea {
            id: bg
            width: flick.contentWidth; height: flick.contentHeight
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            property point start
            property bool marquee: false
            onWheel: (w) => {
                if (w.modifiers & Qt.ControlModifier) canvas.setZoom(canvas.zoom * (w.angleDelta.y > 0 ? 1.1 : 1 / 1.1))
                else { flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, flick.contentY - w.angleDelta.y / 2))
                       flick.contentX = Math.max(0, Math.min(flick.contentWidth - flick.width, flick.contentX - w.angleDelta.x / 2)) }
            }
            onPressed: (m) => {
                canvas.forceActiveFocus()
                canvas.stopEditing()
                if (!(m.modifiers & (Qt.ShiftModifier | Qt.ControlModifier))) EditorOps.selection = []
                start = Qt.point(m.x, m.y); marquee = m.button === Qt.LeftButton
            }
            onPositionChanged: (m) => {
                if (!marquee) return
                band.x = Math.min(start.x, m.x); band.y = Math.min(start.y, m.y)
                band.width = Math.abs(m.x - start.x); band.height = Math.abs(m.y - start.y)
                band.visible = band.width > 3 || band.height > 3
            }
            onReleased: (m) => {
                if (band.visible) {
                    const r = band.mapToItem(page, 0, 0)
                    const x0 = r.x / canvas.zoom, y0 = r.y / canvas.zoom, x1 = x0 + band.width / canvas.zoom, y1 = y0 + band.height / canvas.zoom
                    const sel = (m.modifiers & (Qt.ShiftModifier | Qt.ControlModifier)) ? EditorOps.selection.slice() : []
                    EditorOps.elements.forEach((e, i) => { if (!e.locked && canvas.touches(e, x0, y0, x1, y1) && sel.indexOf(i) < 0) sel.push(i) })
                    EditorOps.selection = sel
                }
                band.visible = false; marquee = false
                if (m.button === Qt.RightButton) canvas.contextMenuRequested(m.x, m.y)
            }
        }
        Rectangle { id: band; visible: false; color: Qt.alpha(Theme.canvas, 0.15); border.color: Theme.canvas; border.width: 1; z: 10 }

        Item {
            id: page
            objectName: "editPage"
            x: (flick.contentWidth - width) / 2
            y: (flick.contentHeight - height) / 2
            width: canvas.slide.width * canvas.zoom
            height: canvas.slide.height * canvas.zoom
            onXChanged: hRuler.origin = page.mapToItem(hRuler, 0, 0).x
            onYChanged: vRuler.origin = page.mapToItem(vRuler, 0, 0).y

            Rectangle { anchors.fill: parent; anchors.margins: -1; color: "transparent"; border.color: "#000"; border.width: 1 }
            EditorSlideView {
                objectName: "editCanvas"
                anchors.fill: parent
                skip: EditorOps.editingIndex
            }
            // user alignment guides (Slide tab / double-click ruler)
            Repeater {
                model: EditorOps.props["slide.guides"] || []
                Rectangle {
                    required property var modelData
                    color: "#8800C8FF"
                    x: modelData.vertical ? modelData.location * canvas.zoom : 0
                    y: modelData.vertical ? 0 : modelData.location * canvas.zoom
                    width: modelData.vertical ? 1 : page.width
                    height: modelData.vertical ? page.height : 1
                }
            }

            Repeater {
                model: elems
                delegate: Item {
                    id: box
                    required property int index
                    required property real ex
                    required property real ey
                    required property real ew
                    required property real eh
                    required property real erot
                    required property string ename
                    required property bool elocked
                    required property bool ehidden
                    required property string ekind
                    required property bool eoverflow
                    required property bool easpect
                    readonly property bool selected: EditorOps.selection.indexOf(index) >= 0
                    x: ex * canvas.zoom; y: ey * canvas.zoom
                    width: ew * canvas.zoom; height: eh * canvas.zoom
                    rotation: erot
                    opacity: ehidden ? 0.35 : 1

                    // drag state (slide units)
                    property var starts: []
                    property point pressAt
                    property bool toggle        // Shift or Ctrl on a selected object: a click takes it out, a drag moves the selection

                    MouseArea {
                        id: body
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        cursorShape: box.elocked ? Qt.ArrowCursor : Qt.SizeAllCursor
                        onPressed: (m) => {
                            canvas.forceActiveFocus()
                            if (canvas.editing >= 0 && canvas.editing !== box.index) canvas.stopEditing()
                            const multi = m.modifiers & (Qt.ShiftModifier | Qt.ControlModifier)
                            let sel = EditorOps.selection.slice()
                            if (multi && m.button === Qt.LeftButton) {
                                const k = sel.indexOf(box.index)
                                if (k < 0) sel.push(box.index)
                                box.toggle = k >= 0
                            } else if (sel.indexOf(box.index) < 0) sel = [box.index]
                            EditorOps.selection = sel
                            if (m.button !== Qt.LeftButton) return
                            EditorOps.beginGesture()
                            box.pressAt = mapToItem(page, m.x, m.y)
                            box.starts = sel.map(i => ({ i: i, e: canvas.frozen(i) }))
                        }
                        onPositionChanged: (m) => {
                            if (!pressed || !(pressedButtons & Qt.LeftButton) || box.starts.length === 0) return
                            const p = mapToItem(page, m.x, m.y)
                            if (box.toggle && Math.hypot(p.x - box.pressAt.x, p.y - box.pressAt.y) < 4) return
                            box.toggle = false
                            let dx = (p.x - box.pressAt.x) / canvas.zoom, dy = (p.y - box.pressAt.y) / canvas.zoom
                            const level = m.modifiers & Qt.ShiftModifier, across = Math.abs(dx) > Math.abs(dy)
                            if (level) { if (across) dy = 0; else dx = 0 }
                            const me = canvas.outer(box.starts.find(s => s.i === box.index).e)
                            canvas.snapX = null; canvas.snapY = null
                            if (!(m.modifiers & Qt.AltModifier)) {
                                const t = canvas.snapTargets(box.starts.map(s => s.i))
                                const sx = canvas.snapAxis([me.x + dx, me.x + dx + me.w / 2, me.x + dx + me.w], t.xs)
                                const sy = canvas.snapAxis([me.y + dy, me.y + dy + me.h / 2, me.y + dy + me.h], t.ys)
                                if (sx && (!level || across)) { dx += sx.d; canvas.snapX = sx.at }
                                if (sy && (!level || !across)) { dy += sy.d; canvas.snapY = sy.at }
                            }
                            for (const s of box.starts)
                                if (!s.e.locked) EditorOps.setGeometry(s.i, s.e.x + dx, s.e.y + dy, s.e.w, s.e.h)
                        }
                        onCanceled: { EditorOps.endGesture(); canvas.snapX = null; canvas.snapY = null; box.starts = [] }
                        onReleased: {
                            EditorOps.endGesture()
                            canvas.snapX = null; canvas.snapY = null; box.starts = []
                            if (box.toggle) { box.toggle = false; EditorOps.selection = EditorOps.selection.filter(i => i !== box.index) }
                        }
                        onClicked: (m) => { if (m.button === Qt.RightButton) canvas.contextMenuRequested(-1, -1) }
                        onDoubleClicked: canvas.startEditing(box.index)
                    }

                    // selection / hover outline
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: -1
                        color: "transparent"
                        border.width: box.selected ? 1.5 : 1
                        border.color: box.selected ? (box.elocked ? Theme.textDim : Theme.canvas) : "#88FFFFFF"
                        visible: box.selected || body.containsMouse
                    }
                    Icon {
                        visible: box.selected && box.elocked
                        name: "lock"; size: 14; color: Theme.text
                        anchors { right: parent.right; top: parent.top; margins: 3 }
                    }

                    // resize handles: 0 TL 1 T 2 TR 3 R 4 BR 5 B 6 BL 7 L
                    Repeater {
                        model: box.selected && !box.elocked && canvas.editing !== box.index && EditorOps.selection.length === 1 ? 8 : 0
                        Rectangle {
                            id: handle
                            required property int index
                            readonly property int sx: [-1, 0, 1, 1, 1, 0, -1, -1][index]
                            readonly property int sy: [-1, -1, -1, 0, 1, 1, 1, 0][index]
                            width: 9; height: 9;
                            color: "white"; border.color: Theme.canvas
                            x: (sx + 1) / 2 * box.width - width / 2
                            y: (sy + 1) / 2 * box.height - height / 2
                            property var g0
                            property point p0
                            MouseArea {
                                anchors.fill: parent
                                anchors.margins: -3
                                cursorShape: handle.sx * handle.sy > 0 ? Qt.SizeFDiagCursor : handle.sx * handle.sy < 0 ? Qt.SizeBDiagCursor
                                           : handle.sx ? Qt.SizeHorCursor : Qt.SizeVerCursor
                                onReleased: { EditorOps.endGesture(); canvas.snapX = null; canvas.snapY = null }
                                onCanceled: { EditorOps.endGesture(); canvas.snapX = null; canvas.snapY = null }
                                onPressed: (m) => { EditorOps.beginGesture(); handle.g0 = canvas.frozen(box.index); handle.p0 = mapToItem(page, m.x, m.y) }
                                onPositionChanged: (m) => {
                                    if (!pressed) return
                                    const g = handle.g0, p = mapToItem(page, m.x, m.y)
                                    const th = -g.rotation * Math.PI / 180
                                    const dx = (p.x - handle.p0.x) / canvas.zoom, dy = (p.y - handle.p0.y) / canvas.zoom
                                    let lx = dx * Math.cos(th) - dy * Math.sin(th), ly = dx * Math.sin(th) + dy * Math.cos(th)
                                    // the edges under the handle snap; not of a turned object, nor both at once when the proportions are kept
                                    canvas.snapX = null; canvas.snapY = null
                                    if (!(m.modifiers & Qt.AltModifier) && g.rotation % 360 === 0 && !((g.aspectLock || (m.modifiers & Qt.ShiftModifier)) && handle.sx && handle.sy)) {
                                        const t = canvas.snapTargets([box.index])
                                        const ax = handle.sx ? canvas.snapAxis([g.x + (handle.sx > 0 ? g.w : 0) + lx], t.xs) : null
                                        const ay = handle.sy ? canvas.snapAxis([g.y + (handle.sy > 0 ? g.h : 0) + ly], t.ys) : null
                                        if (ax) { lx += ax.d; canvas.snapX = ax.at }
                                        if (ay) { ly += ay.d; canvas.snapY = ay.at }
                                    }
                                    let nw = Math.max(4, g.w + handle.sx * lx), nh = Math.max(4, g.h + handle.sy * ly)
                                    if ((g.aspectLock || (m.modifiers & Qt.ShiftModifier)) && handle.sx && handle.sy) {
                                        const k = Math.max(nw / g.w, nh / g.h); nw = g.w * k; nh = g.h * k
                                    } else if (g.aspectLock) { if (handle.sx) nh = g.h * nw / g.w; else nw = g.w * nh / g.h }
                                    // keep the opposite edge fixed, in the rotated frame
                                    const cx = handle.sx * (nw - g.w) / 2, cy = handle.sy * (nh - g.h) / 2
                                    const r = g.rotation * Math.PI / 180
                                    const ncx = g.x + g.w / 2 + cx * Math.cos(r) - cy * Math.sin(r)
                                    const ncy = g.y + g.h / 2 + cx * Math.sin(r) + cy * Math.cos(r)
                                    EditorOps.setGeometry(box.index, ncx - nw / 2, ncy - nh / 2, nw, nh)
                                }
                            }
                        }
                    }
                    // rotation handle
                    Rectangle {
                        visible: box.selected && !box.elocked && canvas.editing !== box.index && EditorOps.selection.length === 1
                        x: box.width / 2 - 0.5; y: -22; width: 1; height: 18; color: Theme.canvas
                        Rectangle {
                            width: 11; height: 11; radius: 6; color: "white"; border.color: Theme.canvas
                            x: -5; y: -10
                            MouseArea {
                                anchors.fill: parent; anchors.margins: -3
                                cursorShape: Qt.CrossCursor
                                onPressed: EditorOps.beginGesture()
                                onReleased: EditorOps.endGesture()
                                onCanceled: EditorOps.endGesture()
                                onPositionChanged: (m) => {
                                    if (!pressed) return
                                    const c = box.mapToItem(page, box.width / 2, box.height / 2)
                                    const p = mapToItem(page, m.x, m.y)
                                    let a = Math.atan2(p.y - c.y, p.x - c.x) * 180 / Math.PI + 90
                                    if (m.modifiers & Qt.ShiftModifier) a = Math.round(a / 15) * 15
                                    else if (Math.abs(((a % 90) + 90) % 90) < 3 || Math.abs(((a % 90) + 90) % 90) > 87) a = Math.round(a / 90) * 90
                                    EditorOps.setRotation(box.index, a)
                                }
                            }
                        }
                    }
                    // text overflow "+" (SPEC §3.2.1): click grows the box to fit
                    Rectangle {
                        visible: box.eoverflow && canvas.editing !== box.index
                        width: 16; height: 16;
                        color: Theme.warn
                        x: box.width / 2 - 8; y: box.height - 8
                        Text { anchors.centerIn: parent; text: "+"; font.bold: true; color: "black" }
                        MouseArea { anchors.fill: parent; onClicked: EditorOps.fitTextHeight(box.index) }
                    }

                    // on-canvas rich text editor
                    Loader {
                        active: canvas.editing === box.index
                        anchors.fill: parent
                        sourceComponent: Item {
                            readonly property var p: EditorOps.props
                            readonly property real k: EditorOps.dpi / 72   // TextEdit px per slide unit
                            Rectangle { anchors.fill: parent; color: "transparent"; border.color: Theme.canvas; border.width: 1.5 }
                            TextEdit {
                                id: te
                                objectName: "canvasTextEdit"
                                x: (p.ml || 0) * canvas.zoom
                                property real shift: 0
                                y: (p.mt || 0) * canvas.zoom + shift * scale
                                property real fit: 1        // of a text that is scaled to its box
                                function relayout() { if (!te) return; fit = EditorOps.textFit(textDocument); shift = EditorOps.textShift(textDocument) }
                                onContentHeightChanged: Qt.callLater(relayout)
                                onTextChanged: Qt.callLater(relayout)
                                width: Math.max(1, box.ew - (p.ml || 0) - (p.mr || 0)) * k / fit
                                height: Math.max(1, box.eh - (p.mt || 0) - (p.mb || 0)) * k / fit
                                scale: canvas.zoom / k * fit
                                transformOrigin: Item.TopLeft
                                textFormat: TextEdit.RichText
                                wrapMode: TextEdit.Wrap
                                color: "white"
                                font.family: "Arial"; font.pointSize: 72
                                selectByMouse: true
                                persistentSelection: true
                                selectionColor: Qt.alpha(Theme.canvas, 0.45)
                                verticalAlignment: [TextEdit.AlignTop, TextEdit.AlignVCenter, TextEdit.AlignBottom][p.valign || 0]
                                Component.onCompleted: {
                                    EditorOps.beginText(textDocument, box.index)
                                    selectAll()
                                    forceActiveFocus()
                                    canvas.textItem = te
                                }
                                onSelectionStartChanged: EditorOps.setTextSelection(selectionStart, selectionEnd)
                                onSelectionEndChanged: EditorOps.setTextSelection(selectionStart, selectionEnd)
                                Keys.onEscapePressed: canvas.stopEditing()
                                Keys.onPressed: (e) => { if (e.matches(StandardKey.Paste)) { EditorOps.pasteText(textDocument, selectionStart, selectionEnd); e.accepted = true } }
                            }
                        }
                    }
                }
            }

            // live snap guides
            Rectangle { visible: canvas.snapX !== null; x: (canvas.snapX || 0) * canvas.zoom; y: -2000; width: 1; height: page.height + 4000; color: "#FF2D9B"; z: 20 }
            Rectangle { visible: canvas.snapY !== null; y: (canvas.snapY || 0) * canvas.zoom; x: -2000; height: 1; width: page.width + 4000; color: "#FF2D9B"; z: 20 }
        }
    }
}
