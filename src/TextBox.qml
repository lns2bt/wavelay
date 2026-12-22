import QtQuick

// A line of text to type in: Enter or leaving it takes it, Escape doesn't.
Rectangle {
    id: box

    property string original
    property string name
    property bool keepsText: false // The owner sets the text itself.
    property alias text: input.text
    property alias maximumLength: input.maximumLength
    signal taken(string text)
    signal dropped()

    onOriginalChanged: if (!keepsText) input.text = original
    Component.onCompleted: if (!keepsText) input.text = original

    implicitHeight: 32
    implicitWidth: 180
    radius: Math.min(4, theme.radius)
    color: Qt.alpha(theme.foreground, input.activeFocus ? 0.14 : 0.07)
    border.width: input.activeFocus ? 2 : 1
    border.color: input.activeFocus ? theme.accent : Qt.alpha(theme.foreground, 0.14)

    function take() {
        box.taken(input.text);
        if (!keepsText)
            input.text = original; // As the backend has it now, or as it was.
    }

    TextInput {
        id: input
        objectName: "input"
        anchors.fill: parent
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        verticalAlignment: Text.AlignVCenter
        font.pixelSize: 14
        color: theme.foreground
        selectionColor: theme.accent
        selectedTextColor: theme.accentForeground
        selectByMouse: true
        clip: true
        activeFocusOnTab: true
        Accessible.name: box.name
        onActiveFocusChanged: activeFocus ? selectAll() : box.take()
        Keys.onReturnPressed: { box.take(); selectAll(); }
        Keys.onEnterPressed: { box.take(); selectAll(); }
        Keys.onEscapePressed: {
            if (box.keepsText) box.dropped(); else text = box.original;
            focus = false;
        }
    }
}
