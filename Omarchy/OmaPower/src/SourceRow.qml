import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "ui.js" as Ui

// Both settings pages use this grid. A source column vanishes on a
// desktop, including its controls and tab stops.
Item {
    id: row
    required property var choices
    required property string title
    property string field
    property string glyph
    property var sides: ({})
    property var saved: ({})
    property bool buttons: false
    readonly property bool head: field === ""
    readonly property bool narrow: width < 830
    readonly property var sources: backend.hasBattery ? ["ac", "battery"] : ["ac"]
    signal chosen(string source, var value)

    Layout.fillWidth: true
    implicitHeight: head ? (narrow ? 32 : 41) : (narrow ? 40 : 54)
    function options(side) {
        const value = side[field]
        if (field === "power") return choices.powerButtonActions(backend.canHibernate, value)
        if (field === "lid") return choices.lidActions(backend.canHibernate, value)
        if (field === "powerMode") return choices.powerModes(backend.powerModes, value)
        if (field === "sleepMode") return choices.sleepModes(backend.canHibernate, backend.canSuspendThenHibernate, value)
        return choices.durations(choices.timeoutSteps, value)
    }

    Rectangle { visible: !row.head; width: parent.width; height: 1; color: Ui.line(theme) }
    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: row.narrow ? 12 : 18
        anchors.rightMargin: anchors.leftMargin
        spacing: row.narrow ? 10 : 16
        RowLayout {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            spacing: 10
            Icon {
                visible: !row.head
                name: row.glyph
                size: 17
                color: Ui.tint(theme, row.field === "powerMode" ? "speed" : row.field)
            }
            Label {
                Layout.fillWidth: true
                text: row.title
                font.weight: row.head ? Font.DemiBold : Font.Medium
                font.pixelSize: row.head ? 12 : 13
                color: row.head ? Ui.dim(theme) : Ui.ink(theme)
                wrapMode: Text.Wrap
            }
        }
        Repeater {
            model: row.sources
            delegate: Item {
                id: cell
                required property string modelData
                readonly property var side: row.sides && row.sides[modelData] || ({})
                readonly property var prior: row.saved && row.saved[modelData]
                readonly property bool current: (modelData === "battery") === backend.onBattery
                Layout.preferredWidth: Math.floor(row.width * (backend.hasBattery ? 0.285 : 0.44))
                Layout.fillHeight: true
                RowLayout {
                    visible: row.head
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 6
                    Icon {
                        name: cell.modelData === "ac" ? "plug" : "battery"
                        size: 16
                        color: sourceLabel.color
                    }
                    Label {
                        id: sourceLabel
                        text: row.choices.sourceName(cell.modelData)
                        color: cell.current ? Ui.accent(theme) : Ui.dim(theme)
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }
                }
                Loader {
                    active: !row.head
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width
                    height: row.narrow ? 30 : 33
                    sourceComponent: SettingCombo {
                        objectName: (row.buttons ? "button-" : "setting-") + row.field + "-" + cell.modelData
                        Accessible.name: qsTr("%1, %2").arg(row.title).arg(row.choices.sourceName(cell.modelData))
                        choices: row.options(cell.side)
                        value: cell.side[row.field]
                        changed: !!cell.prior && cell.prior[row.field] !== value
                        enabled: !backend.busy && (row.field !== "sleepMode" || cell.side.sleep > 0)
                        onChosen: function(v) { row.chosen(cell.modelData, v) }
                    }
                }
            }
        }
    }
}
