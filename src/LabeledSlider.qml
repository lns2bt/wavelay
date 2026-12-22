import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// A slider between its name and its value.
RowLayout {
    id: row

    property string label
    property string valueText
    property alias from: slider.from
    property alias to: slider.to
    property alias stepSize: slider.stepSize
    property real value
    signal moved(real value)

    spacing: 8
    Label {
        text: row.label
        font.pixelSize: 14
        elide: Text.ElideRight
        Layout.preferredWidth: 118
    }
    Slider {
        id: slider
        objectName: "slider"
        focusPolicy: Qt.NoFocus
        Layout.fillWidth: true
        Layout.preferredHeight: 32
        value: row.value
        onMoved: row.moved(value)
        // Moving the handle by hand breaks the binding above, and the keys
        // and the command line change the value too.
        Connections {
            target: row
            function onValueChanged() { slider.value = row.value; }
        }
    }
    Label {
        text: row.valueText
        font.pixelSize: 14
        horizontalAlignment: Text.AlignRight
        Layout.preferredWidth: 62
    }
}
