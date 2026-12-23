import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Everything there is to set, beside the picture while editing.
Rectangle {
    id: panel

    required property var picture
    property bool help: false
    // Which of the user's own palettes is being edited, or -1.
    property int editedPalette: -1
    signal done()
    signal full()
    signal dragged(real dx, real dy)

    readonly property var styles: [qsTr("Aurora"), qsTr("Bars"), qsTr("Line"), qsTr("Wave"), qsTr("Spectrogram"), qsTr("Horizon"), qsTr("Orbit"), qsTr("Eclipse"), qsTr("Galaxy"), qsTr("Meteors"),
                                         qsTr("Black hole"), qsTr("Saturn"), qsTr("Nebula"), qsTr("Warp")]
    readonly property var palettes: [qsTr("Northern lights"), qsTr("Sunrise"), qsTr("Omarchy theme"), qsTr("Rainbow"), qsTr("Album cover")]

    // The picture stays the same while its colors are being picked.
    onEditedPaletteChanged: backend.autoHeld = editedPalette >= 0
    function editPalette() {
        if (backend.palette >= backend.builtInPalettes)
            editedPalette = backend.palette - backend.builtInPalettes;
        else
            newPalette();
    }
    // Starts from the colors that are showing, which beats starting from black.
    function newPalette() {
        if (backend.addPalette(qsTr("My colors"), picture.paletteColors(backend.palette)))
            editedPalette = backend.palette - backend.builtInPalettes;
    }
    function firstField() { opacityRow.numberField.entry.forceActiveFocus(Qt.TabFocusReason); }

    implicitWidth: 1080
    implicitHeight: content.implicitHeight + 32
    color: Qt.alpha(theme.background, 0.94)
    border.color: Qt.alpha(theme.foreground, 0.16)
    radius: theme.radius

    // Clicks beside the buttons stay here rather than moving the picture, and
    // leave the field that was being typed in.
    MouseArea {
        id: background
        objectName: "panelBackground"
        anchors.fill: parent
        property point from
        cursorShape: pressed ? Qt.ClosedHandCursor : Qt.ArrowCursor
        onPressed: mouse => {
            panel.forceActiveFocus();
            from = Qt.point(mouse.x, mouse.y);
        }
        onPositionChanged: mouse => panel.dragged(mouse.x - from.x, mouse.y - from.y)
        onWheel: wheel => wheel.accepted = true
    }

    ColumnLayout {
        id: content
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 20
        anchors.topMargin: 16
        spacing: 12

        Loader {
            active: panel.editedPalette >= 0
            visible: active
            Layout.fillWidth: true
            sourceComponent: PaletteEditor {
                objectName: "editor"
                paletteIndex: panel.editedPalette
                onDone: { panel.forceActiveFocus(); panel.editedPalette = -1; }
            }
        }

        ColumnLayout {
            visible: panel.editedPalette < 0
            Layout.fillWidth: true
            spacing: 12

            Flow {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: panel.styles
                    delegate: PanelButton {
                        required property int index
                        required property string modelData
                        objectName: "style" + index
                        key: index < 10 ? String((index + 1) % 10) : "⇧" + (index - 9)
                        text: modelData
                        current: backend.style === index
                        onClicked: backend.style = index
                    }
                }
                PanelButton {
                    objectName: "auto"
                    key: "A"
                    text: qsTr("Auto")
                    toggle: true
                    implicitHeight: 36
                    on: backend.autoMode
                    onClicked: backend.autoMode = !backend.autoMode
                }
            }

            // How the pictures change by themselves, and which take part.
            Flow {
                objectName: "autoOptions"
                visible: backend.autoMode
                Layout.fillWidth: true
                spacing: 6
                Row {
                    spacing: 8
                    Label { text: qsTr("Change every"); font.pixelSize: 14; anchors.verticalCenter: parent.verticalCenter }
                    NumberField {
                        objectName: "autoSeconds"
                        name: qsTr("Change every")
                        height: 30
                        from: 5; to: 3600; step: 5
                        unit: "s"
                        value: backend.autoSeconds
                        onCommitted: value => backend.autoSeconds = Math.round(value)
                    }
                    Item { width: 4; height: 1 }
                }
                PanelButton { objectName: "autoOnBeat"; toggle: true; text: qsTr("On the beat"); on: backend.autoOnBeat; onClicked: backend.autoOnBeat = !backend.autoOnBeat }
                PanelButton { objectName: "autoShuffle"; toggle: true; text: qsTr("Random order"); on: backend.autoShuffle; onClicked: backend.autoShuffle = !backend.autoShuffle }
                PanelButton { objectName: "autoColors"; toggle: true; text: qsTr("Colors too"); on: backend.autoColors; onClicked: backend.autoColors = !backend.autoColors }
            }
            Flow {
                visible: backend.autoMode
                Layout.fillWidth: true
                spacing: 6
                Label { text: qsTr("Pictures"); font.pixelSize: 14; height: 30; verticalAlignment: Text.AlignVCenter; rightPadding: 6 }
                Repeater {
                    model: panel.styles
                    delegate: PanelButton {
                        required property int index
                        required property string modelData
                        objectName: "rotate" + index
                        toggle: true
                        text: modelData
                        on: backend.autoStyles.includes(index)
                        onClicked: backend.setAutoStyle(index, !on)
                    }
                }
            }

            // Two rows at most; with more palettes than that, it scrolls.
            Flickable {
                id: shelf
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(swatches.height, 100)
                contentHeight: swatches.height
                clip: contentHeight > height
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: shelf.contentHeight > shelf.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }

                Flow {
                    id: swatches
                    width: shelf.width - 12
                    spacing: 8
                    Repeater {
                        model: backend.paletteCount
                        delegate: AbstractButton {
                            id: swatch
                            required property int index
                            readonly property bool own: index >= backend.builtInPalettes
                            readonly property var tones: panel.picture.paletteColors(index)
                            readonly property bool current: backend.palette === index
                            objectName: "palette" + index
                            focusPolicy: Qt.NoFocus
                            hoverEnabled: true
                            width: Math.floor((swatches.width - 6 * 8) / 7)
                            height: 46
                            onClicked: backend.palette = index
                            onDoubleClicked: if (own) panel.editPalette()
                            contentItem: Item {
                                Rectangle {
                                    width: parent.width
                                    height: 18
                                    radius: Math.min(4, theme.radius)
                                    border.width: swatch.current ? 2 : 0
                                    border.color: theme.foreground
                                    opacity: swatch.current || swatch.hovered ? 1 : 0.65
                                    gradient: Gradient {
                                        orientation: Gradient.Horizontal
                                        GradientStop { position: 0.00; color: swatch.tones[0] }
                                        GradientStop { position: 0.25; color: swatch.tones[1] }
                                        GradientStop { position: 0.50; color: swatch.tones[2] }
                                        GradientStop { position: 0.75; color: swatch.tones[3] }
                                        GradientStop { position: 1.00; color: swatch.tones[4] }
                                    }
                                }
                                Label {
                                    anchors.bottom: parent.bottom
                                    width: parent.width
                                    text: swatch.own ? (backend.customPalettes[swatch.index - backend.builtInPalettes]?.name ?? "")
                                                     : panel.palettes[swatch.index]
                                    textFormat: Text.PlainText
                                    elide: Text.ElideRight
                                    horizontalAlignment: Text.AlignHCenter
                                    font.pixelSize: 13
                                    font.bold: swatch.current
                                }
                            }
                        }
                    }
                    PanelButton {
                        objectName: "newPalette"
                        key: "N"
                        text: qsTr("New")
                        onClicked: panel.newPalette()
                    }
                    PanelButton {
                        objectName: "editPalette"
                        visible: backend.palette >= backend.builtInPalettes
                        key: "E"
                        text: qsTr("Edit")
                        onClicked: panel.editPalette()
                    }
                }
            }

            GridLayout {
                Layout.fillWidth: true
                columns: 3
                columnSpacing: 24
                rowSpacing: 2
                uniformCellWidths: true

                LabeledSlider {
                    id: opacityRow
                    objectName: "opacity"
                    Layout.fillWidth: true
                    label: qsTr("Opacity")
                    unit: "%"
                    from: 5; to: 100; keyStep: 5
                    value: backend.opacity * 100
                    onMoved: value => backend.opacity = value / 100
                }
                LabeledSlider {
                    objectName: "shade"
                    Layout.fillWidth: true
                    label: qsTr("Darken video")
                    unit: "%"
                    from: 0; to: 100; keyStep: 5
                    value: backend.shade * 100
                    onMoved: value => backend.shade = value / 100
                }
                LabeledSlider {
                    objectName: "sensitivity"
                    Layout.fillWidth: true
                    label: qsTr("Sensitivity")
                    unit: "dB"
                    from: -15; to: 15; stepSize: 1
                    value: backend.sensitivity
                    onMoved: value => backend.sensitivity = value
                }
                LabeledSlider {
                    objectName: "smoothness"
                    Layout.fillWidth: true
                    label: qsTr("Smoothness")
                    unit: "%"
                    from: 0; to: 100; keyStep: 5
                    value: backend.smoothness * 100
                    onMoved: value => backend.smoothness = value / 100
                }
                LabeledSlider {
                    objectName: "delay"
                    Layout.fillWidth: true
                    label: qsTr("Sound delay")
                    unit: "ms"
                    from: 0; to: 3000; stepSize: 10; keyStep: 10
                    value: backend.delay
                    onMoved: value => backend.delay = Math.round(value)
                }
                Label {
                    objectName: "status"
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    font.pixelSize: 14
                    color: backend.error !== "" ? theme.colors.red : theme.foreground
                    opacity: backend.error !== "" ? 1 : 0.65
                    text: backend.error !== "" ? qsTr("Can't hear PipeWire: %1").arg(backend.error)
                        : !backend.audible ? qsTr("No sound is playing")
                        : qsTr("For slow speakers, until it's on the beat")
                }
            }

            // Where the picture is, in percent of the screen.
            Flow {
                Layout.fillWidth: true
                spacing: 18
                Repeater {
                    model: [
                        { name: qsTr("Left"), part: "x" }, { name: qsTr("Top"), part: "y" },
                        { name: qsTr("Width"), part: "width" }, { name: qsTr("Height"), part: "height" }
                    ]
                    delegate: Row {
                        id: place
                        required property var modelData
                        spacing: 8
                        Label { text: place.modelData.name; font.pixelSize: 14; anchors.verticalCenter: parent.verticalCenter }
                        NumberField {
                            objectName: "region-" + place.modelData.part
                            name: place.modelData.name
                            unit: "%"
                            from: place.modelData.part === "width" ? 10 : place.modelData.part === "height" ? 8 : 0
                            value: backend.region[place.modelData.part] * 100
                            onCommitted: value => {
                                const r = backend.region, p = place.modelData.part;
                                backend.region = Qt.rect(p === "x" ? value / 100 : r.x, p === "y" ? value / 100 : r.y,
                                                         p === "width" ? value / 100 : r.width, p === "height" ? value / 100 : r.height);
                            }
                        }
                    }
                }
            }

            // The words over the picture.
            Flow {
                Layout.fillWidth: true
                spacing: 6
                PanelButton {
                    objectName: "showTitle"
                    key: "T"
                    text: qsTr("Song title")
                    toggle: true
                    on: backend.showTitle
                    onClicked: backend.showTitle = !backend.showTitle
                }
                PanelButton {
                    objectName: "showProgress"
                    key: "L"
                    text: qsTr("Song progress")
                    toggle: true
                    on: backend.showProgress
                    onClicked: backend.showProgress = !backend.showProgress
                }
                PanelButton {
                    objectName: "progressPulse"
                    key: "Z"
                    text: qsTr("Pulse progress")
                    toggle: true
                    on: backend.progressPulse
                    onClicked: backend.progressPulse = !backend.progressPulse
                }
                PanelButton {
                    objectName: "showClock"
                    key: "K"
                    text: qsTr("Clock")
                    toggle: true
                    on: backend.showClock
                    onClicked: backend.showClock = !backend.showClock
                }
                PanelButton {
                    objectName: "showMoon"
                    key: "O"
                    text: qsTr("Moon")
                    toggle: true
                    on: backend.showMoon
                    onClicked: backend.showMoon = !backend.showMoon
                }
                PanelButton {
                    objectName: "titleColors"
                    key: "P"
                    text: qsTr("Pulse colors")
                    toggle: true
                    on: backend.titleColors
                    onClicked: backend.titleColors = !backend.titleColors
                }
                PanelButton {
                    objectName: "titlePulse"
                    key: "B"
                    text: qsTr("Swell on the beat")
                    toggle: true
                    on: backend.titlePulse
                    onClicked: backend.titlePulse = !backend.titlePulse
                }
            }
            // Where they are: 0 % is one side of the screen, 100 % the other.
            Flow {
                Layout.fillWidth: true
                spacing: 18
                Repeater {
                    model: [
                        { heading: qsTr("Song title"), name: qsTr("Left"), block: "titlePlace", part: "x" },
                        { heading: "", name: qsTr("Top"), block: "titlePlace", part: "y" },
                        { heading: qsTr("Clock and moon"), name: qsTr("Left"), block: "clockPlace", part: "x" },
                        { heading: "", name: qsTr("Top"), block: "clockPlace", part: "y" }
                    ]
                    delegate: Row {
                        id: spot
                        required property var modelData
                        spacing: 8
                        Label {
                            visible: text !== ""
                            text: spot.modelData.heading
                            font.pixelSize: 14
                            opacity: 0.65
                            rightPadding: 6
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Label { text: spot.modelData.name; font.pixelSize: 14; anchors.verticalCenter: parent.verticalCenter }
                        NumberField {
                            objectName: spot.modelData.block + "-" + spot.modelData.part
                            name: spot.modelData.name
                            unit: "%"
                            value: backend[spot.modelData.block][spot.modelData.part] * 100
                            onCommitted: value => {
                                const place = backend[spot.modelData.block];
                                backend[spot.modelData.block] = spot.modelData.part === "x" ? Qt.point(value / 100, place.y)
                                                                                            : Qt.point(place.x, value / 100);
                            }
                        }
                    }
                }
            }
            GridLayout {
                Layout.fillWidth: true
                columns: 3
                columnSpacing: 24
                uniformCellWidths: true
                LabeledSlider {
                    objectName: "titleOpacity"
                    Layout.fillWidth: true
                    label: qsTr("Title opacity")
                    unit: "%"
                    from: 5; to: 100; keyStep: 5
                    value: backend.titleOpacity * 100
                    onMoved: value => backend.titleOpacity = value / 100
                }
                LabeledSlider {
                    objectName: "titleShade"
                    Layout.fillWidth: true
                    label: qsTr("Darken behind")
                    unit: "%"
                    from: 0; to: 100; keyStep: 5
                    value: backend.titleShade * 100
                    onMoved: value => backend.titleShade = value / 100
                }
                LabeledSlider {
                    objectName: "titleSize"
                    Layout.fillWidth: true
                    label: qsTr("Title size")
                    unit: "%"
                    from: 50; to: 300; keyStep: 10
                    value: backend.titleSize * 100
                    onMoved: value => backend.titleSize = value / 100
                }
            }

            Flow {
                Layout.fillWidth: true
                spacing: 6
                PanelButton { key: "F"; text: qsTr("Fill screen"); onClicked: panel.full() }
                PanelButton { key: "M"; text: qsTr("Next screen"); visible: Qt.application.screens.length > 1; onClicked: backend.nextScreenRequested() }
                PanelButton { key: "R"; text: qsTr("Reset"); onClicked: backend.resetSettings() }
                PanelButton { key: "?"; text: qsTr("Shortcuts"); current: panel.help; onClicked: panel.help = !panel.help }
                PanelButton { key: "Q"; text: qsTr("Quit"); onClicked: backend.quitRequested() }
                PanelButton { objectName: "done"; key: "Esc"; text: qsTr("Done"); current: true; onClicked: panel.done() }
            }

            GridLayout {
                objectName: "help"
                visible: panel.help
                Layout.fillWidth: true
                columns: 6
                columnSpacing: 16
                rowSpacing: 4
                Repeater {
                    model: [
                        "1 – 0, ⇧1 – ⇧4", qsTr("Choose the picture"), "A", qsTr("Change by itself"), "Tab", qsTr("Type in numbers"),
                        "C", qsTr("Next colors"), "N", qsTr("New colors"), "E", qsTr("Edit your colors"),
                        "+  −", qsTr("Opacity"), "D", qsTr("Darken video"), "F", qsTr("Fill screen"),
                        "← ↑ ↓ →", qsTr("Move"), "Shift + ← ↑ ↓ →", qsTr("Resize"), "T", qsTr("Song title"),
                        "L", qsTr("Song progress"), "K", qsTr("Clock"), "O", qsTr("Moon"),
                        "P", qsTr("Pulse colors"), "B", qsTr("Swell on the beat"), "Z", qsTr("Pulse progress")
                    ]
                    delegate: Label {
                        required property int index
                        required property string modelData
                        text: modelData
                        font.pixelSize: 13
                        font.bold: index % 2 === 0
                        color: index % 2 === 0 ? theme.accent : theme.foreground
                    }
                }
            }
        }
    }
}
