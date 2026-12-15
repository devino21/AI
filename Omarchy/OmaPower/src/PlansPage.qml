import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "ui.js" as Ui

Item {
    id: page
    required property var choices
    required property bool artwork
    signal editRequested(string planId)
    signal createRequested()
    signal autoRequested()
    signal awakeRequested()
    signal useRequested(string planId, bool isNew)

    readonly property bool narrow: width < 900
    readonly property string source: backend.onBattery ? "battery" : "ac"
    readonly property bool automatic: backend.saved.autoSwitch.enabled
    readonly property var active: backend.saved.plans.find(function(p) { return p.id === backend.activePlan }) || null
    readonly property bool editable: backend.plans.some(function(p) { return p.id === backend.activePlan })
    readonly property string kind: choices.planKind(active)
    readonly property color tint: Ui.tint(theme, kind)
    readonly property bool held: backend.serviceEnabled && backend.saved.options.appsKeepAwake && backend.inhibitors.length > 0

    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth
        ColumnLayout {
            width: parent.width
            spacing: 0
            Callout {
                objectName: "serviceBanner"
                visible: !backend.serviceEnabled
                Layout.fillWidth: true
                Layout.topMargin: 12
                icon: "alert"
                tint: Ui.hint(theme)
                text: qsTr("Idle timers are off. Install OmaPower’s service to replace Omarchy’s idle service.")
                Pill {
                    kind: "filled"
                    text: qsTr("Install service")
                    enabled: !backend.busy
                    onClicked: backend.installService()
                }
            }

            Rectangle {
                objectName: "hero"
                Layout.fillWidth: true
                Layout.topMargin: page.narrow ? 10 : 20
                implicitHeight: hero.implicitHeight + 2
                color: Ui.card(theme)
                border.color: Ui.mix(Ui.line(theme), page.tint, 0.28)
                radius: 15
                ColumnLayout {
                    id: hero
                    anchors.fill: parent
                    anchors.margins: 1
                    spacing: 0
                    Item {
                        Layout.fillWidth: true
                        implicitHeight: page.narrow ? 82 : page.artwork ? Math.max(130, Math.min(180, width / 7.15)) : 95
                        Image {
                            anchors.fill: parent
                            objectName: "planArtwork"
                            visible: page.artwork
                            source: page.artwork ? "qrc:/art/" + page.kind + ".png" : ""
                            mipmap: true
                            mirror: Qt.locale(translator.language).textDirection === Qt.RightToLeft
                        }
                        ColumnLayout {
                            anchors.left: parent.left
                            anchors.leftMargin: page.narrow ? 17 : 24
                            anchors.verticalCenter: parent.verticalCenter
                            width: page.artwork ? parent.width * 0.48 : parent.width - 60
                            spacing: page.narrow ? 2 : 5
                            RowLayout {
                                spacing: 8
                                Rectangle { color: kindLabel.color; implicitHeight: 7; implicitWidth: 7; radius: 4 }
                                Label {
                                    id: kindLabel
                                    text: page.automatic ? qsTr("Automatic plan") : qsTr("Active plan")
                                    color: page.artwork ? Ui.neon(page.kind) : page.tint
                                    font.weight: Font.Bold
                                    font.pixelSize: page.narrow ? 10 : 11
                                    font.letterSpacing: 1.3
                                    font.capitalization: Font.AllUppercase
                                }
                            }
                            Label {
                                objectName: "activePlanName"
                                Layout.fillWidth: true
                                textFormat: Text.PlainText
                                text: page.choices.planName(page.active)
                                color: page.artwork ? "#ffffff" : Ui.ink(theme)
                                font.pixelSize: page.narrow ? 24 : 32
                                font.weight: Font.Bold
                                font.letterSpacing: -0.7
                                elide: Text.ElideRight
                            }
                            RowLayout {
                                spacing: 10
                                Label {
                                    text: page.choices.sourceName(page.source)
                                    color: page.artwork ? "#d3dffe" : Ui.dim(theme)
                                    font.pixelSize: page.narrow ? 12 : 13
                                }
                                Rectangle { implicitWidth: 3; implicitHeight: 3; radius: 2; color: "#89a5c6" }
                                Pill {
                                    objectName: "editActivePlan"
                                    text: page.editable ? qsTr("Edit plan") : qsTr("Pending deletion")
                                    enabled: page.editable
                                    glyph: "pencil"
                                    kind: "link"
                                    tint: kindLabel.color
                                    size: page.narrow ? 12 : 13
                                    implicitHeight: page.narrow ? 20 : 23
                                    onClicked: page.editRequested(backend.activePlan)
                                }
                            }
                        }
                    }
                    Item {
                        Layout.fillWidth: true
                        Layout.leftMargin: page.narrow ? 16 : 24
                        Layout.rightMargin: page.narrow ? 16 : 24
                        implicitHeight: Math.max(page.narrow ? 56 : 78, (schedule.visible ? schedule.implicitHeight : paused.implicitHeight) + 14)
                        Timeline {
                            id: schedule
                            objectName: "activeSchedule"
                            width: parent.width
                            anchors.verticalCenter: parent.verticalCenter
                            visible: !paused.visible
                            choices: page.choices
                            side: page.active ? page.active[page.source] : null
                        }
                        RowLayout {
                            id: paused
                            visible: backend.stayAwake || page.held || !backend.serviceEnabled
                            width: parent.width
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 12
                            Icon { name: "pause"; size: 24; color: Ui.accent(theme) }
                            Label {
                                Layout.fillWidth: true
                                textFormat: Text.PlainText
                                text: !backend.serviceEnabled ? qsTr("OmaPower’s idle service is disabled.")
                                    : backend.stayAwake ? qsTr("Stay awake is on. Idle timers are paused.")
                                    : qsTr("Idle timers paused by apps (%1).").arg(backend.inhibitors.length)
                                wrapMode: Text.Wrap
                                font.weight: Font.Medium
                            }
                            Pill {
                                visible: backend.serviceEnabled
                                text: backend.stayAwake ? qsTr("Resume timers") : qsTr("View requests")
                                onClicked: backend.stayAwake ? backend.setStayAwake(false) : page.awakeRequested()
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: page.narrow ? 8 : 18
                Layout.bottomMargin: page.narrow ? 7 : 12
                spacing: 10
                Label {
                    Layout.fillWidth: true
                    text: qsTr("Power plans")
                    font.pixelSize: page.narrow ? 17 : 18
                    font.weight: Font.DemiBold
                }
                Pill {
                    objectName: "autoPlans"
                    kind: page.automatic ? "soft" : "ghost"
                    glyph: "switching"
                    text: page.automatic ? qsTr("Auto-switch on") : qsTr("Auto-switch")
                    implicitHeight: page.narrow ? 30 : 33
                    onClicked: page.autoRequested()
                }
                Pill {
                    objectName: "createPlan"
                    glyph: "plus"
                    text: qsTr("New plan")
                    implicitHeight: page.narrow ? 30 : 33
                    onClicked: page.createRequested()
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.bottomMargin: page.narrow ? 9 : 16
                implicitHeight: rows.implicitHeight + 2
                color: Ui.card(theme)
                radius: 12
                border.color: Ui.line(theme)
                ColumnLayout {
                    id: rows
                    anchors.fill: parent
                    anchors.margins: 1
                    spacing: 0
                    PlanTile { Layout.fillWidth: true; choices: page.choices }
                    Repeater {
                        model: backend.plans
                        delegate: PlanTile {
                            required property var modelData
                            required property int index
                            last: index === backend.plans.length - 1
                            choices: page.choices
                            plan: modelData
                            Layout.fillWidth: true
                            onUseRequested: page.useRequested(plan.id, previous === null)
                            onEditRequested: page.editRequested(plan.id)
                        }
                    }
                }
            }
        }
    }
}
