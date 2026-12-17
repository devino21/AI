import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A group of settings under a heading.
ColumnLayout {
    id: section

    property string title
    default property alias rows: rowColumn.data

    Layout.fillWidth: true
    spacing: 8

    Label {
        Layout.topMargin: 18
        Layout.leftMargin: 2
        text: section.title
        font.pixelSize: 14
        font.weight: Font.DemiBold
    }

    ColumnLayout {
        id: rowColumn
        Layout.fillWidth: true
        spacing: 4
    }
}
