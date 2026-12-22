import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// A slider between its name and its value, which can be typed in as well.
RowLayout {
    id: row

    property string label
    property alias numberField: field
    property alias unit: field.unit
    property alias from: slider.from
    property alias to: slider.to
    property alias stepSize: slider.stepSize
    property alias keyStep: field.step
    property real value
    signal moved(real value)

    spacing: 6
    Label {
        text: row.label
        font.pixelSize: 14
        elide: Text.ElideRight
        Layout.preferredWidth: 104
    }
    Slider {
        id: slider
        objectName: "slider"
        focusPolicy: Qt.NoFocus
        Layout.fillWidth: true
        Layout.preferredWidth: 110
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
    NumberField {
        id: field
        objectName: "field"
        name: row.label
        from: slider.from
        to: slider.to
        value: row.value
        onCommitted: value => row.moved(value)
    }
}
