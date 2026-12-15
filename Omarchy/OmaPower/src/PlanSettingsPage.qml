import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "ui.js" as Ui

Item {
    id: page
    required property var choices
    required property string planId
    signal planPicked(string planId)
    signal renameRequested(string planId)
    signal deleteRequested(string planId)

    readonly property var plan: backend.plans.find(function(p) { return p.id === page.planId }) || backend.plans[0]
    readonly property var savedPlan: backend.saved.plans.find(function(p) { return p.id === page.plan.id }) || null
    readonly property var sources: backend.hasBattery ? ["ac", "battery"] : ["ac"]
    readonly property bool narrow: width < 840
    readonly property bool sleepChoices: backend.canHibernate || backend.canSuspendThenHibernate
        || sources.some(function(src) { return page.plan[src].sleepMode !== "suspend" })

    readonly property var notes: {
        const out = []
        for (const src of sources) {
            const side = plan[src]
            const name = choices.sourceName(src)
            if (side.displayOff && side.screensaver && side.displayOff <= side.screensaver)
                out.push(qsTr("%1: the screen turns off before the screensaver can run.").arg(name))
            if (!side.lock)
                out.push(qsTr("%1: there is no lock timer. The machine still locks before sleep.").arg(name))
            if (side.sleep && side.lock > side.sleep)
                out.push(qsTr("%1: the machine locks as it goes to sleep, before the lock timer.").arg(name))
            if (side.sleep && ((side.sleepMode === "hibernate" && !backend.canHibernate)
                || (side.sleepMode === "suspend-then-hibernate" && !backend.canSuspendThenHibernate)))
                out.push(qsTr("%1: this sleep action is unavailable on this machine.").arg(name))
            if (backend.powerModes.length && backend.powerModes.indexOf(side.powerMode) < 0)
                out.push(qsTr("%1: the selected power mode is unavailable.").arg(name))
        }
        return out
    }

    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth
        ColumnLayout {
            width: parent.width
            spacing: page.narrow ? 10 : 16
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: page.narrow ? 10 : 20
                spacing: page.narrow ? 6 : 12
                Label { text: qsTr("Plan settings"); font.pixelSize: page.narrow ? 20 : 23; font.weight: Font.Bold }
                SettingCombo {
                    objectName: "planPicker"
                    Layout.preferredWidth: page.narrow ? 172 : 205
                    Accessible.name: qsTr("Plan to edit")
                    choices: page.choices.planOptions(backend.plans)
                    value: page.plan.id
                    onChosen: function(id) { page.planPicked(id) }
                }
                Icon { visible: current.visible; name: "check"; size: 16; color: Ui.accent(theme) }
                Label {
                    id: current
                    visible: page.plan.id === backend.activePlan
                    text: qsTr("Active")
                    color: Ui.accent(theme)
                    font.weight: Font.DemiBold
                }
                Item { Layout.fillWidth: true }
                Pill {
                    visible: !page.plan.builtin
                    glyph: "pencil"
                    hint: qsTr("Rename plan")
                    kind: "bare"
                    onClicked: page.renameRequested(page.plan.id)
                }
                Pill {
                    visible: !page.plan.builtin
                    glyph: "trash"
                    hint: qsTr("Delete plan")
                    kind: "bare"
                    onClicked: page.deleteRequested(page.plan.id)
                }
                Pill {
                    objectName: "resetPlan"
                    kind: "ghost"
                    glyph: "restore"
                    text: qsTr("Restore defaults")
                    onClicked: backend.resetPlan(page.plan.id)
                }
            }
            Rectangle {
                Layout.fillWidth: true
                color: Ui.card(theme)
                border.color: Ui.line(theme)
                radius: 12
                implicitHeight: grid.implicitHeight + 2
                ColumnLayout {
                    id: grid
                    anchors.fill: parent
                    anchors.margins: 1
                    spacing: 0
                    SourceRow { choices: page.choices; title: qsTr("Plan setting") }
                    Repeater {
                        model: [
                            ["screensaver", "screensaver", qsTr("Start screensaver after")],
                            ["displayOff", "monitorOff", qsTr("Turn screen off after")],
                            ["lock", "lock", qsTr("Lock screen after")],
                            ["sleep", "sleep", page.sleepChoices ? qsTr("Sleep or hibernate after") : qsTr("Sleep after")],
                            ["sleepMode", "power", qsTr("Sleep action")],
                            ["powerMode", "speed", qsTr("Power mode")]
                        ]
                        delegate: SourceRow {
                            required property var modelData
                            choices: page.choices
                            field: modelData[0]
                            glyph: modelData[1]
                            title: modelData[2]
                            visible: (field !== "powerMode" || backend.powerModes.length > 0)
                                && (field !== "sleepMode" || page.sleepChoices)
                            implicitHeight: page.narrow ? (page.sleepChoices ? 37 : 40) : page.sleepChoices ? 48 : 58
                            sides: page.plan
                            saved: page.savedPlan
                            onChosen: function(src, v) { backend.setPlanValue(page.plan.id, src, field, v) }
                        }
                    }
                }
            }
            Rectangle {
                Layout.fillWidth: true
                color: Ui.card(theme)
                radius: 12
                border.color: Ui.line(theme)
                implicitHeight: preview.implicitHeight + (page.narrow ? 18 : 28)
                ColumnLayout {
                    id: preview
                    anchors.fill: parent
                    anchors.margins: page.narrow ? 9 : 14
                    spacing: page.narrow ? 8 : 13
                    RowLayout {
                        visible: !page.narrow || !page.sleepChoices
                        Label { text: qsTr("Idle preview"); font.pixelSize: 15; font.weight: Font.DemiBold; Layout.fillWidth: true }
                        Label { text: qsTr("Times start at your last activity"); color: Ui.dim(theme); font.pixelSize: 12 }
                    }
                    Repeater {
                        model: page.sources
                        delegate: RowLayout {
                            required property string modelData
                            Layout.fillWidth: true
                            spacing: 7
                            Icon { name: modelData === "ac" ? "plug" : "battery"; size: 15; color: Ui.dim(theme) }
                            Label {
                                Layout.preferredWidth: page.narrow ? 71 : 94
                                text: page.choices.sourceName(modelData)
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                            }
                            Timeline {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                preview: true
                                choices: page.choices
                                side: page.plan[modelData]
                            }
                        }
                    }
                }
            }
            Callout {
                Layout.fillWidth: true
                Layout.bottomMargin: 12
                visible: page.notes.length > 0
                icon: "alert"
                tint: Ui.hint(theme)
                text: page.notes.join("\n")
            }
        }
    }
}
