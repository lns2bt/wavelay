import QtQuick

// The frame around the picture while editing: drag inside to move it, drag an
// edge or a corner to resize it. It snaps to the edges and the middle of the
// screen when it comes close.
Item {
    id: frame

    required property color accent
    readonly property int grip: 18
    readonly property int snap: 14

    // The region as it was when the drag started, in pixels, and where.
    property rect before
    property point from

    function begin(mouse, area) {
        frame.forceActiveFocus(); // Out of a field that was being typed in.
        before = Qt.rect(x, y, width, height);
        from = area.mapToItem(parent, mouse.x, mouse.y);
    }
    function snapped(value, targets) {
        for (const target of targets)
            if (Math.abs(value - target) < snap)
                return target;
        return value;
    }
    function drag(mouse, area, horizontal, vertical) {
        const at = area.mapToItem(parent, mouse.x, mouse.y);
        const dx = at.x - from.x, dy = at.y - from.y;
        const w = parent.width, h = parent.height;
        let left = before.x, top = before.y;
        let right = before.x + before.width, bottom = before.y + before.height;
        if (horizontal === 0 && vertical === 0) {
            left = snapped(left + dx, [0, (w - before.width) / 2, w - before.width]);
            top = snapped(top + dy, [0, (h - before.height) / 2, h - before.height]);
            backend.region = Qt.rect(left / w, top / h, before.width / w, before.height / h);
            return;
        }
        // The dragged edge stops short of the opposite one, instead of pushing it.
        const least = Qt.size(w * 0.1, h * 0.08);
        if (horizontal < 0) left = Math.max(0, Math.min(right - least.width, snapped(left + dx, [0, w / 2])));
        if (horizontal > 0) right = Math.min(w, Math.max(left + least.width, snapped(right + dx, [w, w / 2])));
        if (vertical < 0) top = Math.max(0, Math.min(bottom - least.height, snapped(top + dy, [0, h / 2])));
        if (vertical > 0) bottom = Math.min(h, Math.max(top + least.height, snapped(bottom + dy, [h, h / 2])));
        backend.region = Qt.rect(left / w, top / h, (right - left) / w, (bottom - top) / h);
    }

    Rectangle {
        anchors.fill: parent
        color: "transparent"
        border.width: 1
        border.color: Qt.alpha(frame.accent, 0.55)
    }

    MouseArea {
        id: mover
        objectName: "mover"
        anchors.fill: parent
        cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
        onPressed: mouse => frame.begin(mouse, mover)
        onPositionChanged: mouse => frame.drag(mouse, mover, 0, 0)
        onWheel: wheel => backend.opacity += wheel.angleDelta.y > 0 ? 0.05 : -0.05
    }

    Repeater {
        model: [
            { h: -1, v: 0, cursor: Qt.SizeHorCursor }, { h: 1, v: 0, cursor: Qt.SizeHorCursor },
            { h: 0, v: -1, cursor: Qt.SizeVerCursor }, { h: 0, v: 1, cursor: Qt.SizeVerCursor },
            { h: -1, v: -1, cursor: Qt.SizeFDiagCursor }, { h: 1, v: 1, cursor: Qt.SizeFDiagCursor },
            { h: 1, v: -1, cursor: Qt.SizeBDiagCursor }, { h: -1, v: 1, cursor: Qt.SizeBDiagCursor }
        ]
        delegate: MouseArea {
            id: handle
            required property var modelData
            readonly property bool corner: modelData.h !== 0 && modelData.v !== 0
            objectName: "handle" + modelData.h + modelData.v

            // Half outside of the frame, except where the screen ends.
            width: modelData.h === 0 ? frame.width - 2 * frame.grip : corner ? frame.grip * 2 : frame.grip
            height: modelData.v === 0 ? frame.height - 2 * frame.grip : corner ? frame.grip * 2 : frame.grip
            x: modelData.h === 0 ? frame.grip
                                 : Math.max(-frame.x, Math.min(frame.parent.width - frame.x - width,
                                                               (modelData.h > 0 ? frame.width : 0) - width / 2))
            y: modelData.v === 0 ? frame.grip
                                 : Math.max(-frame.y, Math.min(frame.parent.height - frame.y - height,
                                                               (modelData.v > 0 ? frame.height : 0) - height / 2))
            hoverEnabled: true
            cursorShape: modelData.cursor
            onPressed: mouse => frame.begin(mouse, handle)
            onPositionChanged: mouse => { if (pressed) frame.drag(mouse, handle, modelData.h, modelData.v); }
        }
    }

    // What the eye sees of the handles: an angle at each corner, a dash on each side.
    Repeater {
        model: [[0, 0], [1, 0], [0, 1], [1, 1]]
        delegate: Item {
            id: angle
            required property var modelData
            x: modelData[0] * (frame.width - width)
            y: modelData[1] * (frame.height - height)
            width: 26
            height: 26
            Rectangle { width: 26; height: 4; y: angle.modelData[1] * 22; color: frame.accent }
            Rectangle { width: 4; height: 26; x: angle.modelData[0] * 22; color: frame.accent }
        }
    }
    Repeater {
        model: [[0.5, 0], [0.5, 1], [0, 0.5], [1, 0.5]]
        delegate: Rectangle {
            required property var modelData
            readonly property bool flat: modelData[0] === 0.5
            width: flat ? 34 : 4
            height: flat ? 4 : 34
            x: modelData[0] * (frame.width - width)
            y: modelData[1] * (frame.height - height)
            color: frame.accent
        }
    }
}
