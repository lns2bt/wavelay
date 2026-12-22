import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// A flat button with the key that does the same, filled when it's the current
// choice. As a toggle it has a box to tick, and Tab goes there.
AbstractButton {
    id: button

    property string key
    property bool current: false
    property bool toggle: false
    property bool on: false

    focusPolicy: toggle ? Qt.TabFocus : Qt.NoFocus
    hoverEnabled: true
    leftPadding: 12
    rightPadding: 12
    implicitHeight: toggle ? 30 : 36
    implicitWidth: contentItem.implicitWidth + leftPadding + rightPadding
    Accessible.role: toggle ? Accessible.CheckBox : Accessible.Button
    Accessible.checked: on

    background: Rectangle {
        radius: theme.radius
        color: button.current ? theme.accent
             : Qt.alpha(theme.foreground, button.pressed ? 0.24 : button.hovered ? 0.16 : 0.08)
        border.width: button.visualFocus ? 2 : 0
        border.color: button.current ? theme.foreground : theme.accent
    }
    contentItem: Item {
        implicitWidth: row.implicitWidth
        implicitHeight: row.implicitHeight
        Row {
            id: row
            anchors.centerIn: parent
            spacing: 7
            Rectangle {
                visible: button.toggle
                anchors.verticalCenter: parent.verticalCenter
                width: 14
                height: 14
                radius: Math.min(3, theme.radius)
                color: button.on ? theme.accent : "transparent"
                border.width: 1
                border.color: button.on ? theme.accent : Qt.alpha(theme.foreground, 0.5)
                Label {
                    anchors.centerIn: parent
                    visible: button.on
                    text: "✓"
                    font.pixelSize: 11
                    font.bold: true
                    color: theme.accentForeground
                }
            }
            Label {
                visible: button.key !== ""
                text: button.key
                font.pixelSize: 12
                font.bold: true
                anchors.verticalCenter: parent.verticalCenter
                color: button.current ? theme.accentForeground : theme.foreground
                opacity: 0.6
            }
            Label {
                text: button.text
                font.pixelSize: button.toggle ? 13 : 14
                anchors.verticalCenter: parent.verticalCenter
                color: button.current ? theme.accentForeground : theme.foreground
            }
        }
    }
}
