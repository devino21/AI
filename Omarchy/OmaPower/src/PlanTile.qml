import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "ui.js" as Ui

// Use the same column widths for the header and every plan. Activating a
// plan is deliberately confined to the button.
Rectangle {
    id: row
    required property var choices
    property var plan: null
    property bool last: false
    readonly property bool header: !plan
    readonly property bool active: !header && plan.id === backend.activePlan
    readonly property bool narrow: width < 840
    readonly property color tint: Ui.tint(theme, choices.planKind(plan))
    readonly property var previous: {
        if (!plan) return null
        return backend.saved.plans.find(function(item) { return item.id === row.plan.id }) || null
    }
    readonly property bool edited: !!plan && backend.dirty && JSON.stringify(previous) !== JSON.stringify(plan)
    signal useRequested()
    signal editRequested()

    objectName: header ? "planHead" : "plan-" + plan.id
    implicitHeight: header ? (narrow ? 33 : 38) : (narrow ? 57 : 69)
    color: active ? Ui.mix(Ui.card(theme), Ui.accent(theme), theme.light ? 0.08 : 0.10) : "transparent"
    Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: Ui.line(theme); visible: !row.header }
    bottomLeftRadius: last ? 11 : 0
    bottomRightRadius: last ? 11 : 0
    Rectangle {
        height: parent.height - (row.last ? 9 : 0)
        width: 3
        anchors.left: parent.left
        bottomLeftRadius: row.last ? 2 : 0
        bottomRightRadius: row.last ? 2 : 0
        color: Ui.accent(theme)
        visible: row.active
    }

    component Cell: ColumnLayout {
        id: cell
        required property string title
        required property string field
        required property real weight
        Layout.fillWidth: true
        Layout.preferredWidth: weight
        Layout.minimumWidth: 0
        spacing: row.narrow ? 2 : 4
        Label {
            visible: row.header
            text: cell.title
            font.pixelSize: 12
            font.weight: Font.DemiBold
            color: Ui.dim(theme)
            Layout.fillWidth: true
            elide: Text.ElideRight
        }
        Repeater {
            model: row.header ? [] : backend.hasBattery ? ["ac", "battery"] : ["ac"]
            delegate: RowLayout {
                id: value
                required property string modelData
                readonly property bool live: (modelData === "battery") === backend.onBattery
                spacing: row.narrow ? 4 : 7
                Layout.fillWidth: true
                Icon {
                    visible: cell.field === "source"
                    name: value.modelData === "battery" ? "battery" : "plug"
                    size: 15
                    color: value.live ? Ui.accent(theme) : Ui.dim(theme)
                }
                Label {
                    Layout.fillWidth: true
                    font.pixelSize: row.narrow ? 12 : 13
                    font.weight: value.live ? Font.Medium : Font.Normal
                    color: value.live ? Ui.ink(theme) : Ui.dim(theme)
                    elide: Text.ElideRight
                    text: {
                        if (!row.plan) return ""
                        if (cell.field === "source") return row.choices.sourceName(value.modelData)
                        const v = row.plan[value.modelData][cell.field]
                        return cell.field === "powerMode" ? row.choices.powerModeText(v)
                             : !v ? qsTr("Never") : row.choices.shortDuration(v)
                    }
                }
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: row.narrow ? 12 : 18
        anchors.rightMargin: row.narrow ? 8 : 14
        spacing: row.narrow ? 6 : 10
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredWidth: row.narrow ? 182 : 196
            Layout.minimumWidth: 0
            spacing: row.narrow ? 7 : 11
            Rectangle {
                visible: !row.header
                implicitWidth: row.narrow ? 30 : 37
                implicitHeight: implicitWidth
                radius: 9
                color: Ui.alpha(row.tint, 0.14)
                Icon {
                    anchors.centerIn: parent
                    name: row.choices.planIcon(row.plan)
                    size: row.narrow ? 18 : 21
                    color: row.tint
                }
            }
            ColumnLayout {
                spacing: 2
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Label {
                    Layout.fillWidth: true
                    text: row.header ? qsTr("Plan") : row.choices.planName(row.plan)
                    textFormat: Text.PlainText
                    font.pixelSize: row.header ? 12 : row.narrow ? 13 : 14
                    font.weight: Font.DemiBold
                    color: row.header ? Ui.dim(theme) : Ui.ink(theme)
                    elide: Text.ElideRight
                }
                Label {
                    visible: row.edited
                    text: row.previous ? qsTr("Unsaved edits") : qsTr("New plan")
                    font.pixelSize: 11
                    color: Ui.hint(theme)
                }
            }
        }
        Cell { visible: backend.hasBattery; weight: 116; field: "source"; title: qsTr("Power source") }
        Cell { weight: 94; field: "displayOff"; title: qsTr("Screen off") }
        Cell { weight: 78; field: "lock"; title: qsTr("Lock") }
        Cell { weight: 79; field: "sleep"; title: qsTr("Sleep") }
        Cell { weight: 116; field: "powerMode"; title: qsTr("Power mode") }
        Item {
            Layout.preferredWidth: row.narrow ? 108 : 124
            Layout.minimumWidth: Layout.preferredWidth
            Layout.fillHeight: true
            RowLayout {
                visible: !row.header
                anchors.fill: parent
                spacing: row.narrow ? 3 : 10
                Pill {
                    visible: !row.active
                    objectName: row.plan ? "use-" + row.plan.id : ""
                    text: row.previous ? qsTr("Use plan") : qsTr("Save & use")
                    size: row.narrow ? 12 : 13
                    kind: "ghost"
                    enabled: !backend.busy
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    onClicked: row.useRequested()
                }
                RowLayout {
                    visible: row.active
                    Layout.fillWidth: true
                    spacing: 5
                    Item { Layout.fillWidth: true }
                    Icon { name: "check"; size: 16; color: Ui.accent(theme) }
                    Label { text: qsTr("Active"); color: Ui.accent(theme); font.weight: Font.DemiBold }
                    Item { Layout.fillWidth: true }
                }
                Pill {
                    objectName: row.plan ? "edit-" + row.plan.id : ""
                    glyph: "pencil"
                    kind: "bare"
                    hint: qsTr("Edit plan")
                    onClicked: row.editRequested()
                }
            }
        }
    }
}
