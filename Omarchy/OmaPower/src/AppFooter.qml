import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "ui.js" as Ui

Rectangle {
    id: bar
    required property int page
    signal shortcutsRequested()
    signal serviceRequested()
    readonly property bool narrow: width < 900
    readonly property bool saving: backend.busy || backend.dirty || backend.restartPending
    implicitHeight: narrow ? 54 : 60
    color: Ui.sunken(theme)
    Rectangle { width: parent.width; height: 1; color: bar.saving ? Ui.accent(theme) : Ui.line(theme) }
    RowLayout {
        visible: !bar.saving
        anchors.fill: parent
        anchors.leftMargin: bar.narrow ? 16 : 24
        anchors.rightMargin: bar.narrow ? 12 : 17
        spacing: 8
        RowLayout {
            visible: bar.page === 0
            spacing: bar.narrow ? 5 : 8
            Repeater {
                model: [["lock", "lock", qsTr("Lock now")], ["display-off", "monitorOff", qsTr("Turn screen off")],
                        ["sleep", "sleep", qsTr("Sleep")], ["hibernate", "snowflake", qsTr("Hibernate")]]
                delegate: Pill {
                    required property var modelData
                    objectName: "now-" + modelData[0]
                    visible: modelData[0] !== "hibernate" || backend.canHibernate
                    glyph: modelData[1]
                    text: modelData[2]
                    kind: "ghost"
                    size: bar.narrow ? 12 : 13
                    onClicked: backend.runNow(modelData[0])
                }
            }
        }
        RowLayout {
            visible: bar.page !== 0
            Icon { name: "circle"; color: Ui.dim(theme); size: 16 }
            Label {
                text: backend.errors.length > 0 || backend.loadError ? qsTr("Check settings") : qsTr("All changes saved")
                color: Ui.dim(theme)
                font.pixelSize: 12
            }
        }
        Item { Layout.fillWidth: true }
        Rectangle {
            implicitWidth: 7
            implicitHeight: 7
            radius: 4
            color: backend.serviceEnabled ? Ui.green(theme) : Ui.hint(theme)
        }
        Pill {
            objectName: "serviceStatus"
            text: backend.serviceEnabled ? qsTr("Idle service enabled") : qsTr("Idle service disabled")
            kind: "link"
            size: 12
            tint: Ui.dim(theme)
            onClicked: bar.serviceRequested()
        }
        Rectangle { implicitWidth: 1; implicitHeight: 18; color: Ui.line(theme) }
        Pill { kind: "bare"; glyph: "keyboard"; size: 16; hint: qsTr("Shortcuts (?)"); onClicked: bar.shortcutsRequested() }
    }
    RowLayout {
        objectName: "saveBar"
        visible: bar.saving
        anchors.fill: parent
        anchors.leftMargin: bar.narrow ? 16 : 24
        anchors.rightMargin: anchors.leftMargin
        spacing: 10
        BusyIndicator { visible: backend.busy; running: backend.busy; Layout.preferredHeight: 28; Layout.preferredWidth: 28 }
        Icon { visible: !backend.busy; name: backend.dirty ? "pencil" : "refresh"; size: 16; color: Ui.accent(theme) }
        Label {
            objectName: "status"
            textFormat: Text.PlainText
            Layout.fillWidth: true
            font.weight: Font.Medium
            elide: Text.ElideRight
            text: backend.busy ? backend.progress : backend.dirty ? qsTr("You have unsaved changes.")
                : qsTr("Saved. A change waits for the shell to restart.")
        }
        CheckBox {
            objectName: "restartShell"
            visible: backend.dirty && !backend.busy
            padding: 0
            text: qsTr("Restart shell if needed")
            font.pixelSize: 12
            checked: backend.restartShell
            onToggled: backend.setRestartShell(checked)
        }
        Pill {
            objectName: "cancel"
            visible: backend.dirty && !backend.busy
            text: qsTr("Cancel")
            kind: "ghost"
            onClicked: backend.revert()
        }
        Pill {
            objectName: "save"
            visible: backend.dirty && !backend.busy
            text: qsTr("Save changes")
            kind: "filled"
            onClicked: backend.save()
        }
        Pill {
            objectName: "restartNow"
            visible: backend.restartPending && !backend.dirty && !backend.busy
            text: qsTr("Restart shell now")
            kind: "filled"
            onClicked: backend.restartShellNow()
        }
    }
}
