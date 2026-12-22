import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Makes a palette of the user's own: five colors from the bass to the treble,
// each picked by eye or typed in. The picture shows every change at once.
RowLayout {
    id: editor

    required property int paletteIndex // Among the user's own.
    readonly property var own: backend.customPalettes[paletteIndex] ?? { name: "", colors: ["black", "black", "black", "black", "black"] }
    property int slot: 0
    property bool removing: false
    signal done()

    // Kept apart from the color: a gray has no hue, and black no saturation,
    // and the handles would jump on the way through.
    property real hue: 0
    property real saturation: 1
    property real brightness: 1
    readonly property color picked: Qt.hsva(hue, saturation, brightness, 1)

    function hex(color) { return String(Qt.color(color)).toUpperCase(); }
    function load() {
        const c = Qt.color(own.colors[slot]);
        if (c.hsvHue >= 0)
            hue = c.hsvHue;
        saturation = c.hsvSaturation;
        brightness = c.hsvValue;
        code.text = hex(c);
    }
    function apply() {
        backend.setPaletteColor(paletteIndex, slot, picked);
        code.text = hex(picked);
    }
    function takeCode() {
        const text = code.text.trim().replace(/^#?/, "#");
        if (/^#([0-9a-f]{3}|[0-9a-f]{6})$/i.test(text))
            backend.setPaletteColor(paletteIndex, slot, Qt.color(text));
        load();
    }
    onSlotChanged: { removing = false; load(); }
    onPaletteIndexChanged: { slot = 0; removing = false; load(); }
    Component.onCompleted: load()

    spacing: 20

    // Saturation to the side, brightness upward.
    Rectangle {
        id: square
        objectName: "square"
        readonly property bool takesKeys: true // The arrows belong to it, not to the frame.
        Layout.preferredWidth: 260
        Layout.preferredHeight: 190
        activeFocusOnTab: true
        Accessible.name: qsTr("Saturation and brightness")
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: "white" }
            GradientStop { position: 1; color: Qt.hsva(editor.hue, 1, 1, 1) }
        }
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0; color: "transparent" }
                GradientStop { position: 1; color: "black" }
            }
            border.width: square.activeFocus ? 2 : 0
            border.color: theme.accent
        }
        Rectangle {
            x: editor.saturation * square.width - width / 2
            y: (1 - editor.brightness) * square.height - height / 2
            width: 16
            height: 16
            radius: 8
            color: editor.picked
            border.width: 2
            border.color: editor.brightness > 0.6 && editor.saturation < 0.5 ? "black" : "white"
        }
        MouseArea {
            anchors.fill: parent
            preventStealing: true
            function pick(mouse) {
                editor.saturation = Math.max(0, Math.min(1, mouse.x / width));
                editor.brightness = 1 - Math.max(0, Math.min(1, mouse.y / height));
                editor.apply();
            }
            onPressed: mouse => { square.forceActiveFocus(); pick(mouse); }
            onPositionChanged: mouse => pick(mouse)
        }
        function nudge(ds, dv) {
            editor.saturation = Math.max(0, Math.min(1, editor.saturation + ds));
            editor.brightness = Math.max(0, Math.min(1, editor.brightness + dv));
            editor.apply();
        }
        Keys.onLeftPressed: nudge(-0.02, 0)
        Keys.onRightPressed: nudge(0.02, 0)
        Keys.onUpPressed: nudge(0, 0.02)
        Keys.onDownPressed: nudge(0, -0.02)
    }

    Rectangle {
        id: hueBar
        objectName: "hue"
        readonly property bool takesKeys: true
        Layout.preferredWidth: 26
        Layout.preferredHeight: 190
        activeFocusOnTab: true
        Accessible.name: qsTr("Hue")
        border.width: activeFocus ? 2 : 0
        border.color: theme.accent
        gradient: Gradient {
            GradientStop { position: 0.000; color: "#ff0000" }
            GradientStop { position: 0.167; color: "#ffff00" }
            GradientStop { position: 0.333; color: "#00ff00" }
            GradientStop { position: 0.500; color: "#00ffff" }
            GradientStop { position: 0.667; color: "#0000ff" }
            GradientStop { position: 0.833; color: "#ff00ff" }
            GradientStop { position: 1.000; color: "#ff0000" }
        }
        Rectangle {
            x: -4
            width: parent.width + 8
            height: 6
            y: editor.hue * parent.height - 3
            color: Qt.hsva(editor.hue, 1, 1, 1)
            border.width: 2
            border.color: "white"
        }
        MouseArea {
            anchors.fill: parent
            preventStealing: true
            function pick(mouse) {
                // Not quite 1, which is the same red as 0.
                editor.hue = Math.max(0, Math.min(0.9999, mouse.y / height));
                editor.apply();
            }
            onPressed: mouse => { hueBar.forceActiveFocus(); pick(mouse); }
            onPositionChanged: mouse => pick(mouse)
        }
        function turn(by) {
            editor.hue = (editor.hue + by + 1) % 1;
            editor.apply();
        }
        Keys.onUpPressed: turn(-0.01)
        Keys.onDownPressed: turn(0.01)
    }

    ColumnLayout {
        Layout.fillWidth: true
        Layout.alignment: Qt.AlignTop
        spacing: 12

        RowLayout {
            spacing: 10
            Label { text: qsTr("Name"); font.pixelSize: 14; Layout.preferredWidth: 60 }
            TextBox {
                id: nameBox
                objectName: "paletteName"
                Layout.fillWidth: true
                Layout.maximumWidth: 300
                maximumLength: 40
                name: qsTr("Name")
                original: editor.own.name
                onTaken: text => backend.renamePalette(editor.paletteIndex, text)
            }
        }

        // From the bass on the left to the treble on the right.
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            Repeater {
                model: 5
                delegate: AbstractButton {
                    id: slotButton
                    required property int index
                    objectName: "slot" + index
                    focusPolicy: Qt.TabFocus
                    Layout.fillWidth: true
                    Layout.preferredWidth: 80
                    implicitHeight: 52
                    Accessible.name: qsTr("Color %1").arg(index + 1)
                    onClicked: editor.slot = index
                    background: Rectangle {
                        color: editor.own.colors[slotButton.index]
                        radius: Math.min(4, theme.radius)
                        border.width: editor.slot === slotButton.index ? 3 : slotButton.visualFocus ? 2 : 0
                        border.color: editor.slot === slotButton.index ? theme.foreground : theme.accent
                    }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Label { text: qsTr("Bass"); font.pixelSize: 12; opacity: 0.6 }
            Item { Layout.fillWidth: true }
            Label { text: qsTr("Treble"); font.pixelSize: 12; opacity: 0.6 }
        }

        RowLayout {
            spacing: 10
            Label { text: qsTr("Color"); font.pixelSize: 14; Layout.preferredWidth: 60 }
            TextBox {
                id: code
                objectName: "code"
                Layout.preferredWidth: 100
                maximumLength: 7
                name: qsTr("Color code")
                keepsText: true
                onTaken: editor.takeCode()
                onDropped: editor.load()
            }
            Item { Layout.fillWidth: true }
            PanelButton {
                objectName: "removePalette"
                text: editor.removing ? qsTr("Really delete?") : qsTr("Delete")
                current: editor.removing
                focusPolicy: Qt.TabFocus
                onClicked: {
                    if (!editor.removing) {
                        editor.removing = true;
                        return;
                    }
                    const index = editor.paletteIndex;
                    editor.done();
                    backend.removePalette(index);
                }
            }
            PanelButton {
                objectName: "editorDone"
                key: "Esc"
                text: qsTr("Done")
                current: !editor.removing
                onClicked: editor.done()
            }
        }
    }
}
