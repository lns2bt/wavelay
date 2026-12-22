import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Everything there is to set, beside the picture while editing.
Rectangle {
    id: panel

    required property var picture
    property bool help: false
    signal done()
    signal full()

    readonly property var styles: [qsTr("Aurora"), qsTr("Bars"), qsTr("Line"), qsTr("Wave"), qsTr("Spectrogram"), qsTr("Horizon"), qsTr("Orbit")]
    readonly property var palettes: [qsTr("Northern lights"), qsTr("Sunrise"), qsTr("Omarchy theme"), qsTr("White"), qsTr("Rainbow")]

    function percent(value) {
        // Named, so the number is formatted again when the language changes.
        const language = translator.language;
        return Number(Math.round(value * 100)).toLocaleString(Qt.locale(), 'f', 0) + " %";
    }

    implicitWidth: content.implicitWidth + 40
    implicitHeight: content.implicitHeight + 32
    color: Qt.alpha(theme.background, 0.94)
    border.color: Qt.alpha(theme.foreground, 0.16)
    radius: theme.radius

    // Clicks beside the buttons stay here rather than moving the picture.
    MouseArea { anchors.fill: parent; onWheel: wheel => wheel.accepted = true }

    ColumnLayout {
        id: content
        anchors.centerIn: parent
        width: Math.min(implicitWidth, panel.width - 40)
        spacing: 12

        Flow {
            Layout.fillWidth: true
            Layout.preferredWidth: 760
            spacing: 6
            Repeater {
                model: panel.styles
                delegate: PanelButton {
                    required property int index
                    required property string modelData
                    objectName: "style" + index
                    key: String(index + 1)
                    text: modelData
                    current: backend.style === index
                    onClicked: backend.style = index
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Repeater {
                model: panel.palettes
                delegate: AbstractButton {
                    id: swatch
                    required property int index
                    required property string modelData
                    readonly property var tones: panel.picture.paletteColors(index)
                    objectName: "palette" + index
                    focusPolicy: Qt.NoFocus
                    hoverEnabled: true
                    Layout.fillWidth: true
                    Layout.preferredWidth: 100
                    implicitHeight: 46
                    onClicked: backend.palette = index
                    contentItem: Item {
                        Rectangle {
                            width: parent.width
                            height: 18
                            radius: Math.min(4, theme.radius)
                            border.width: backend.palette === swatch.index ? 2 : 0
                            border.color: theme.foreground
                            opacity: backend.palette === swatch.index || swatch.hovered ? 1 : 0.65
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
                            text: swatch.modelData
                            elide: Text.ElideRight
                            horizontalAlignment: Text.AlignHCenter
                            font.pixelSize: 13
                            font.bold: backend.palette === swatch.index
                        }
                    }
                }
            }
        }

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 28
            rowSpacing: 2

            LabeledSlider {
                objectName: "opacity"
                Layout.fillWidth: true
                Layout.preferredWidth: 360
                label: qsTr("Opacity")
                from: 0.05; to: 1
                value: backend.opacity
                valueText: panel.percent(value)
                onMoved: value => backend.opacity = value
            }
            LabeledSlider {
                Layout.fillWidth: true
                Layout.preferredWidth: 360
                label: qsTr("Darken video")
                from: 0; to: 1
                value: backend.shade
                valueText: panel.percent(value)
                onMoved: value => backend.shade = value
            }
            LabeledSlider {
                Layout.fillWidth: true
                Layout.preferredWidth: 360
                label: qsTr("Sensitivity")
                from: -15; to: 15; stepSize: 1
                value: backend.sensitivity
                valueText: (value > 0 ? "+" : "") + Math.round(value) + " dB"
                onMoved: value => backend.sensitivity = value
            }
            LabeledSlider {
                Layout.fillWidth: true
                Layout.preferredWidth: 360
                label: qsTr("Smoothness")
                from: 0; to: 1
                value: backend.smoothness
                valueText: panel.percent(value)
                onMoved: value => backend.smoothness = value
            }
            LabeledSlider {
                Layout.fillWidth: true
                Layout.preferredWidth: 360
                label: qsTr("Sound delay")
                from: 0; to: 3000; stepSize: 10
                value: backend.delay
                valueText: Math.round(value) + " ms"
                onMoved: value => backend.delay = value
            }
            Label {
                objectName: "status"
                Layout.fillWidth: true
                Layout.preferredWidth: 360
                elide: Text.ElideRight
                font.pixelSize: 14
                color: backend.error !== "" ? theme.colors.red : theme.foreground
                opacity: backend.error !== "" ? 1 : 0.65
                text: backend.error !== "" ? qsTr("Can't hear PipeWire: %1").arg(backend.error)
                    : !backend.audible ? qsTr("No sound is playing")
                    : qsTr("For slow speakers, until it's on the beat")
            }
        }

        Flow {
            Layout.fillWidth: true
            Layout.preferredWidth: 760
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
            columns: 4
            columnSpacing: 16
            rowSpacing: 4
            Repeater {
                model: [
                    "1 – 7", qsTr("Choose the picture"), "C", qsTr("Next colors"),
                    "+  −", qsTr("Opacity"), "D", qsTr("Darken video"),
                    "← ↑ ↓ →", qsTr("Move"), "Shift + ← ↑ ↓ →", qsTr("Resize"),
                    "Esc", qsTr("Done"), "Q", qsTr("Quit")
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
