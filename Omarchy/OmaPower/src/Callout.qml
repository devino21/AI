import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "ui.js" as Ui

// A tinted note with an icon: something to know, or something to do about it.
Rectangle {
    id: callout

    property string icon: "info"
    property color tint: Ui.accent(theme)
    property string text
    default property alias actions: slot.data

    radius: 14
    color: Ui.alpha(tint, 0.12)
    border.width: 1
    border.color: Ui.alpha(tint, 0.35)
    implicitHeight: row.implicitHeight + 20

    RowLayout {
        id: row
        anchors.fill: parent
        anchors.leftMargin: 14
        anchors.rightMargin: 10
        spacing: 10

        Icon {
            name: callout.icon
            size: 18
            color: callout.tint
        }
        Label {
            Layout.fillWidth: true
            text: callout.text
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            font.pixelSize: 12
        }
        RowLayout {
            id: slot
            spacing: 6
        }
    }
}
