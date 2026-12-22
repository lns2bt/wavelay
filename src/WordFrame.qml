import QtQuick

// The frame around a block of words while editing: drag it anywhere. It snaps
// to the edges and the middle of the screen when it comes close.
Item {
    id: frame

    required property Item block
    required property color accent
    signal moved(point place) // From 0 to 1 each way; see Words.

    readonly property int snap: 14
    property point before
    property point from

    x: block.x
    y: block.y
    width: block.width
    height: block.height

    function placed(at, room) {
        if (room <= 0)
            return 0;
        for (const target of [0, room / 2, room])
            if (Math.abs(at - target) < snap)
                return target / room;
        return Math.max(0, Math.min(1, at / room));
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: 8
        color: Qt.alpha(frame.accent, mover.pressed ? 0.26 : mover.containsMouse ? 0.20 : 0.10)
        border.width: 2
        border.color: Qt.alpha(frame.accent, mover.containsMouse || mover.pressed ? 1 : 0.7)
    }
    MouseArea {
        id: mover
        objectName: "wordMover"
        anchors.fill: parent
        anchors.margins: 8
        hoverEnabled: true
        cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
        onPressed: mouse => {
            frame.forceActiveFocus(); // Out of a field that was being typed in.
            frame.before = Qt.point(frame.x, frame.y);
            frame.from = mover.mapToItem(frame.parent, mouse.x, mouse.y);
        }
        onPositionChanged: mouse => {
            if (!pressed)
                return;
            const at = mover.mapToItem(frame.parent, mouse.x, mouse.y);
            frame.moved(Qt.point(frame.placed(frame.before.x + at.x - frame.from.x, frame.parent.width - frame.width),
                                 frame.placed(frame.before.y + at.y - frame.from.y, frame.parent.height - frame.height)));
        }
        onWheel: wheel => backend.titleOpacity += wheel.angleDelta.y > 0 ? 0.05 : -0.05
    }
}
