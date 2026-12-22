import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// A transparent window over the whole screen. The picture is an item inside
// it, so resizing is smooth and its glow is never cut by a window's edge.
ApplicationWindow {
    id: win
    width: 1536
    height: 864
    visible: false
    title: "Wavelay"
    color: "transparent"

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    property rect beforeFull: Qt.rect(0, 0, 0, 0)

    function toggleFull() {
        const r = backend.region;
        if (r.width < 1 || r.height < 1) {
            beforeFull = r;
            backend.region = Qt.rect(0, 0, 1, 1);
        } else {
            backend.region = beforeFull.width > 0 ? beforeFull : Qt.rect(0.04, 0.52, 0.92, 0.44);
        }
    }
    function nudge(dx, dy, dw, dh) {
        const r = backend.region;
        backend.region = Qt.rect(r.x + dx, r.y + dy, r.width + dw, r.height + dh);
    }

    // A field being typed in, or a color picker, keeps the keys to itself.
    readonly property bool typing: activeFocusItem instanceof TextInput || activeFocusItem?.takesKeys === true
    // Keys only arrive while editing; the rest of the time they go to the video.
    component Key: Shortcut { enabled: backend.editing && !win.typing }
    // Keys for what isn't there while a palette is being edited.
    component MainKey: Key { enabled: backend.editing && !win.typing && panel.editedPalette < 0 }

    Connections {
        target: backend
        function onEditingChanged() {
            // Done takes what was being typed, and leaves nothing half open.
            root.forceActiveFocus();
            if (!backend.editing)
                panel.editedPalette = -1;
        }
    }
    Key { sequence: "1"; onActivated: backend.style = 0 }
    Key { sequence: "2"; onActivated: backend.style = 1 }
    Key { sequence: "3"; onActivated: backend.style = 2 }
    Key { sequence: "4"; onActivated: backend.style = 3 }
    Key { sequence: "5"; onActivated: backend.style = 4 }
    Key { sequence: "6"; onActivated: backend.style = 5 }
    Key { sequence: "7"; onActivated: backend.style = 6 }
    MainKey { sequence: "C"; onActivated: backend.palette = (backend.palette + 1) % backend.paletteCount }
    Key { sequence: "+"; onActivated: backend.opacity += 0.05 }
    Key { sequence: "-"; onActivated: backend.opacity -= 0.05 }
    Key { sequence: "D"; onActivated: backend.shade = backend.shade > 0.95 ? 0 : backend.shade + 0.1 }
    Key { sequence: "Left"; onActivated: win.nudge(-0.01, 0, 0, 0) }
    Key { sequence: "Right"; onActivated: win.nudge(0.01, 0, 0, 0) }
    Key { sequence: "Up"; onActivated: win.nudge(0, -0.01, 0, 0) }
    Key { sequence: "Down"; onActivated: win.nudge(0, 0.01, 0, 0) }
    Key { sequence: "Shift+Left"; onActivated: win.nudge(0, 0, -0.01, 0) }
    Key { sequence: "Shift+Right"; onActivated: win.nudge(0, 0, 0.01, 0) }
    Key { sequence: "Shift+Up"; onActivated: win.nudge(0, 0, 0, -0.01) }
    Key { sequence: "Shift+Down"; onActivated: win.nudge(0, 0, 0, 0.01) }
    Key { sequence: "F"; onActivated: win.toggleFull() }
    Key { sequence: "M"; onActivated: backend.nextScreenRequested() }
    MainKey { sequence: "R"; onActivated: backend.resetSettings() }
    Key { sequence: "?"; onActivated: panel.help = !panel.help }
    Key { sequence: "Q"; onActivated: backend.quitRequested() }
    MainKey { sequence: "A"; onActivated: backend.autoMode = !backend.autoMode }
    MainKey { sequence: "T"; onActivated: backend.showTitle = !backend.showTitle }
    MainKey { sequence: "K"; onActivated: backend.showClock = !backend.showClock }
    MainKey { sequence: "L"; onActivated: backend.showProgress = !backend.showProgress }
    MainKey { sequence: "O"; onActivated: backend.showMoon = !backend.showMoon }
    MainKey { sequence: "P"; onActivated: backend.titlePulse = !backend.titlePulse }
    MainKey { sequence: "N"; onActivated: panel.newPalette() }
    MainKey { sequence: "E"; onActivated: panel.editPalette() }
    MainKey { sequence: "Tab"; onActivated: panel.firstField(); enabled: backend.editing && !win.typing && panel.editedPalette < 0 && !(win.activeFocusItem instanceof AbstractButton) }
    // Out of the color picker first, then out of the editor, then done.
    Shortcut {
        sequence: "Escape"
        enabled: backend.editing && !(win.activeFocusItem instanceof TextInput)
        onActivated: {
            if (panel.editedPalette < 0) {
                backend.editing = false;
            } else {
                root.forceActiveFocus();
                panel.editedPalette = -1;
            }
        }
    }
    MainKey { sequence: "Return"; onActivated: backend.editing = false }

    Item {
        id: root
        anchors.fill: parent

        Stage {
            objectName: "stage"
            id: stage
            x: backend.region.x * root.width
            y: backend.region.y * root.height
            width: backend.region.width * root.width
            height: backend.region.height * root.height
            accent: theme.accent
            themeColors: theme.colors
        }

        RegionFrame {
            objectName: "frame"
            visible: backend.editing
            x: stage.x
            y: stage.y
            width: stage.width
            height: stage.height
            accent: theme.accent
        }

        ControlPanel {
            id: panel
            objectName: "panel"
            visible: backend.editing
            picture: stage
            width: Math.min(implicitWidth, root.width - 32)
            // Beside the picture where there's room, over its middle where there isn't.
            readonly property real above: stage.y
            readonly property real below: root.height - stage.y - stage.height
            readonly property real room: height + 32
            x: Math.round((root.width - width) / 2)
            y: Math.round(above >= room && above >= below ? stage.y - height - 16
                          : below >= room ? stage.y + stage.height + 16
                          : above > below ? 16
                          : below > 40 ? root.height - height - 16
                          : (root.height - height) / 2)
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true
            onDone: backend.editing = false
            onFull: win.toggleFull()
        }

        // Started in a silence, the overlay shows nothing at all, so say it's there.
        Rectangle {
            id: hint
            objectName: "hint"
            property bool wanted: true
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 48
            width: hintText.implicitWidth + 40
            height: hintText.implicitHeight + 24
            radius: theme.radius
            color: Qt.alpha(theme.background, 0.9)
            opacity: wanted && !backend.audible && !backend.editing ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: 300 } }
            Timer { running: win.visible; interval: 5000; onTriggered: hint.wanted = false }
            Label {
                id: hintText
                anchors.centerIn: parent
                font.pixelSize: 16
                text: qsTr("Wavelay is waiting for sound. Start it again to adjust it.")
            }
        }
    }
}
