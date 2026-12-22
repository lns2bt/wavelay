import QtQuick
import QtQuick.Controls

// A number to type in: Tab or a click goes there, Enter takes it, Escape
// leaves it as it was, and the up and down keys step through it.
Rectangle {
    id: field

    property real value
    property real from: 0
    property real to: 100
    property real step: 1
    property string unit
    property string name // What a screen reader says.
    signal committed(real value)

    property alias entry: input

    // What the number is right now, as text. A plain one: it's typed in again.
    function format() { return String(Math.round(value)); }
    function take() {
        const typed = parseFloat(input.text.replace(",", ".").replace("−", "-"));
        if (!isNaN(typed) && String(typed) !== format())
            committed(Math.max(from, Math.min(to, typed)));
        input.text = format();
    }
    onValueChanged: input.text = format()
    Component.onCompleted: input.text = format()

    implicitWidth: 74
    implicitHeight: 28
    radius: Math.min(4, theme.radius)
    color: Qt.alpha(theme.foreground, input.activeFocus ? 0.14 : 0.07)
    border.width: input.activeFocus ? 2 : 1
    border.color: input.activeFocus ? theme.accent : Qt.alpha(theme.foreground, 0.14)

    TextInput {
        id: input
        objectName: "input"
        anchors.left: parent.left
        anchors.right: unitLabel.left
        anchors.leftMargin: 6
        anchors.rightMargin: 4
        anchors.verticalCenter: parent.verticalCenter
        horizontalAlignment: Text.AlignRight
        font.pixelSize: 14
        color: theme.foreground
        selectionColor: theme.accent
        selectedTextColor: theme.accentForeground
        selectByMouse: true
        clip: true
        activeFocusOnTab: true
        inputMethodHints: Qt.ImhFormattedNumbersOnly
        validator: RegularExpressionValidator { regularExpression: /[-+−]?[0-9]*[.,]?[0-9]*/ }
        Accessible.name: field.name

        onActiveFocusChanged: activeFocus ? selectAll() : field.take()
        // Not accepted by the validator, "-" or an empty field is no number yet.
        Keys.onReturnPressed: { field.take(); selectAll(); }
        Keys.onEnterPressed: { field.take(); selectAll(); }
        Keys.onEscapePressed: { text = field.format(); focus = false; }
        Keys.onUpPressed: { field.take(); field.committed(Math.min(field.to, field.value + field.step)); selectAll(); }
        Keys.onDownPressed: { field.take(); field.committed(Math.max(field.from, field.value - field.step)); selectAll(); }
    }
    Label {
        id: unitLabel
        anchors.right: parent.right
        anchors.rightMargin: 6
        anchors.verticalCenter: parent.verticalCenter
        text: field.unit
        font.pixelSize: 13
        opacity: 0.6
    }
    MouseArea {
        anchors.fill: unitLabel
        onClicked: input.forceActiveFocus()
    }
}
