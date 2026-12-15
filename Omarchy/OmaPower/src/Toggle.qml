import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "ui.js" as Ui

AbstractButton {
    id: button
    property string iconName
    property bool on
    property string hint
    signal chosen(bool value)
    implicitHeight: 33
    implicitWidth: body.implicitWidth + 6
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    Accessible.role: Accessible.CheckBox
    Accessible.name: text || hint
    Accessible.checked: on
    Accessible.checkable: true
    onClicked: chosen(!on)
    ToolTip.visible: hovered && hint !== ""
    ToolTip.delay: 450
    ToolTip.text: hint
    contentItem: Item {
        RowLayout {
            id: body
            anchors.centerIn: parent
            spacing: 8
            Icon { name: button.iconName; visible: name !== ""; size: 17; color: label.color }
            Label {
                id: label
                visible: text !== ""
                text: button.text
                font.pixelSize: 13
                font.weight: Font.Medium
                color: button.on || button.hovered ? Ui.accent(theme) : Ui.ink(theme)
            }
            Rectangle {
                implicitWidth: 35
                implicitHeight: 20
                radius: height / 2
                color: button.on ? Ui.accent(theme) : Ui.edge(theme)
                border.color: button.visualFocus || button.hovered ? Ui.ink(theme) : "transparent"
                Rectangle {
                    x: (button.on !== button.mirrored) ? 18 : 3
                    y: 3
                    width: 14
                    height: 14
                    radius: 7
                    color: button.on ? Ui.onAccent(theme) : "white"
                    Behavior on x { NumberAnimation { duration: 125 } }
                }
            }
        }
    }
}
