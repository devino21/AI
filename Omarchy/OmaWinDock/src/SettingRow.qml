import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// One setting, as Windows 11's Settings lays it out: what it is and what it
// does on the left, its control on the right, on a card of its own.
Rectangle {
    id: row

    property string title
    property string description
    // Rows that only make sense when another setting is on are dimmed, not
    // hidden, so the page doesn't jump about.
    property bool available: true
    default property alias control: controlSlot.data

    Layout.fillWidth: true
    implicitHeight: Math.max(64, content.implicitHeight + 24)
    radius: Math.min(8, theme.radius)
    color: Qt.tint(theme.background, Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.045))
    border.width: 1
    border.color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.08)

    RowLayout {
        id: content
        anchors.fill: parent
        anchors.leftMargin: 18
        anchors.rightMargin: 14
        spacing: 16
        opacity: row.available ? 1 : 0.45
        enabled: row.available

        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            spacing: 2

            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignLeft
                text: row.title
                font.pixelSize: 14
                elide: Text.ElideRight
            }

            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignLeft
                visible: text.length > 0
                text: row.description
                font.pixelSize: 12
                color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.62)
                wrapMode: Text.WordWrap
            }
        }

        Item {
            id: controlSlot
            Layout.alignment: Qt.AlignVCenter | Qt.AlignRight
            implicitWidth: childrenRect.width
            implicitHeight: childrenRect.height
        }
    }
}
