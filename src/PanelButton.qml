import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// A flat button with the key that does the same, filled when it's the current choice.
AbstractButton {
    id: button

    property string key
    property bool current: false

    focusPolicy: Qt.NoFocus
    hoverEnabled: true
    leftPadding: 12
    rightPadding: 12
    implicitHeight: 36
    implicitWidth: contentItem.implicitWidth + leftPadding + rightPadding

    background: Rectangle {
        radius: theme.radius
        color: button.current ? theme.accent : Qt.alpha(theme.foreground, button.pressed ? 0.24 : button.hovered ? 0.16 : 0.08)
    }
    contentItem: Item {
        implicitWidth: row.implicitWidth
        implicitHeight: row.implicitHeight
        Row {
            id: row
            anchors.centerIn: parent
            spacing: 7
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
                font.pixelSize: 14
                anchors.verticalCenter: parent.verticalCenter
                color: button.current ? theme.accentForeground : theme.foreground
            }
        }
    }
}
