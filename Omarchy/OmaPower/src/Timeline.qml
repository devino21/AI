import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "ui.js" as Ui

RowLayout {
    id: line
    required property var choices
    required property var side
    property bool preview: false
    readonly property bool narrow: width < 780
    readonly property var stages: choices.steps(side, preview)
    spacing: 0

    Repeater {
        model: line.stages
        delegate: RowLayout {
            id: item
            required property int index
            required property var modelData
            readonly property color tint: modelData.key === "timer" ? Ui.dim(theme) : Ui.tint(theme, modelData.key)
            Layout.fillWidth: true
            Layout.preferredWidth: index === line.stages.length - 1 ? labelBlock.implicitWidth + (line.preview ? 29 : 50) : 250
            Layout.maximumWidth: line.preview ? implicitWidth : Infinity
            spacing: line.preview ? 5 : line.narrow ? 7 : 10
            Rectangle {
                visible: !line.preview
                implicitWidth: line.narrow ? 31 : 37
                implicitHeight: implicitWidth
                radius: width / 2
                color: Ui.alpha(item.tint, 0.12)
                Icon {
                    anchors.centerIn: parent
                    name: item.modelData.icon
                    size: line.narrow ? 17 : 20
                    color: item.tint
                }
            }
            Icon {
                visible: line.preview && !line.narrow
                name: item.modelData.icon
                size: 15
                color: item.tint
            }
            GridLayout {
                id: labelBlock
                columns: line.preview ? 2 : 1
                columnSpacing: 5
                rowSpacing: 2
                Layout.minimumWidth: 0
                Layout.fillWidth: false
                Label {
                    Layout.row: line.preview ? 0 : 1
                    Layout.column: 0
                    Layout.minimumWidth: 0
                    Layout.fillWidth: true
                    text: item.modelData.label
                    font.pixelSize: line.preview || line.narrow ? 12 : 13
                    color: Ui.dim(theme)
                    wrapMode: Text.Wrap
                }
                Label {
                    visible: text !== ""
                    Layout.row: 0
                    Layout.column: line.preview ? 1 : 0
                    text: item.modelData.time
                    font.pixelSize: line.preview ? 12 : line.narrow ? 15 : 16
                    font.weight: Font.DemiBold
                    color: Ui.ink(theme)
                }
            }
            Rectangle {
                visible: item.index < line.stages.length - 1
                Layout.fillWidth: !line.preview
                Layout.preferredWidth: line.preview ? 17 : 32
                Layout.minimumWidth: 13
                Layout.leftMargin: line.preview ? 4 : 0
                Layout.rightMargin: line.preview ? 10 : 16
                implicitHeight: 1
                color: Ui.edge(theme)
                Icon {
                    anchors.right: parent.right
                    anchors.rightMargin: -3
                    anchors.verticalCenter: parent.verticalCenter
                    name: "right"
                    size: 12
                    color: Ui.dim(theme)
                    mirror: Qt.locale(translator.language).textDirection === Qt.RightToLeft
                }
            }
        }
    }
    Item { visible: line.preview; Layout.fillWidth: true }
}
