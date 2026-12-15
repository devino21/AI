import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "ui.js" as Ui

Item {
    id: page
    required property var choices
    required property bool artwork
    signal artworkChosen(bool value)
    signal detailsRequested()
    signal autoRequested()

    readonly property bool narrow: width < 840
    readonly property var buttons: backend.draft.buttons
    readonly property bool lidChanged: buttons.ac.lid !== backend.saved.buttons.ac.lid
        || buttons.battery.lid !== backend.saved.buttons.battery.lid
    readonly property bool powerChanged: buttons.ac.power !== backend.saved.buttons.ac.power
        || buttons.battery.power !== backend.saved.buttons.battery.power

    component Preference: RowLayout {
        id: pref
        required property string title
        required property string glyph
        required property string note
        Layout.fillWidth: true
        Layout.leftMargin: page.narrow ? 13 : 18
        Layout.rightMargin: page.narrow ? 13 : 18
        Layout.minimumHeight: page.narrow ? 43 : 54
        spacing: 12
        Rectangle {
            visible: !page.narrow
            property color tint: Ui.tint(theme, pref.glyph)
            implicitWidth: 33
            implicitHeight: 33
            radius: 9
            color: Ui.alpha(tint, 0.11)
            Icon { anchors.centerIn: parent; name: pref.glyph; size: 18; color: parent.tint }
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.topMargin: page.narrow ? 3 : 5
            Layout.bottomMargin: page.narrow ? 3 : 5
            spacing: 2
            Label { text: pref.title; font.pixelSize: 14; font.weight: Font.DemiBold }
            Label {
                Layout.fillWidth: true
                text: pref.note
                textFormat: Text.PlainText
                color: Ui.dim(theme)
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
        }
    }
    component Rule: Rectangle {
        Layout.fillWidth: true
        implicitHeight: 1
        color: Ui.line(theme)
    }
    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth
        ColumnLayout {
            width: parent.width
            spacing: page.narrow ? 10 : 11
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: page.narrow ? 10 : 16
                spacing: 14
                Label { text: qsTr("System"); font.pixelSize: 23; font.weight: Font.Bold }
                Label {
                    Layout.fillWidth: true
                    text: qsTr("Applies to every plan on this machine.")
                    color: Ui.dim(theme)
                    font.pixelSize: 13
                    elide: Text.ElideRight
                }
                Pill {
                    objectName: "deviceDetails"
                    glyph: backend.laptop ? "laptop" : "desktop"
                    kind: "ghost"
                    text: qsTr("Device details")
                    onClicked: page.detailsRequested()
                }
            }
            Rectangle {
                Layout.fillWidth: true
                color: Ui.card(theme)
                radius: 12
                border.color: Ui.line(theme)
                implicitHeight: grid.implicitHeight + 2
                ColumnLayout {
                    id: grid
                    anchors.fill: parent
                    anchors.margins: 1
                    spacing: 0
                    SourceRow {
                        choices: page.choices
                        title: backend.laptop ? qsTr("Buttons and lid") : qsTr("Button action")
                    }
                    Repeater {
                        model: backend.laptop ? ["power", "lid"] : ["power"]
                        delegate: SourceRow {
                            required property string modelData
                            field: modelData
                            glyph: field === "power" ? "power" : "laptop"
                            title: field === "power" ? qsTr("Press power button") : qsTr("Close laptop lid")
                            buttons: true
                            choices: page.choices
                            sides: page.buttons
                            saved: backend.saved.buttons
                            onChosen: function(src, action) { backend.setButton(src, field, action) }
                        }
                    }
                }
            }
            Callout {
                visible: page.lidChanged || page.powerChanged
                Layout.fillWidth: true
                text: [
                    page.lidChanged ? qsTr("Saving lid changes requires your password. Omarchy locks on lid close and keeps running with an external display.") : "",
                    page.powerChanged ? qsTr("OmaPower updates the power key in ~/.config/hypr/bindings.lua for custom actions.") : ""
                ].filter(Boolean).join("\n")
            }
            RowLayout {
                visible: !page.narrow
                Label { Layout.fillWidth: true; text: qsTr("Preferences"); font.pixelSize: 16; font.weight: Font.DemiBold }
                Pill { text: qsTr("Auto-switch"); glyph: "switching"; kind: "bare"; onClicked: page.autoRequested() }
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.bottomMargin: 10
                implicitHeight: prefs.implicitHeight + 2
                color: Ui.card(theme)
                radius: 12
                border.color: Ui.line(theme)
                ColumnLayout {
                    id: prefs
                    anchors.fill: parent
                    anchors.margins: 1
                    spacing: 0
                    Preference {
                        title: qsTr("Lock screen display timeout")
                        note: qsTr("How long the display stays on when locked. Changes require a shell restart.")
                        glyph: "shield"
                        SettingCombo {
                            objectName: "lockScreenDisplayOff"
                            Accessible.name: qsTr("Lock screen display timeout")
                            Layout.preferredWidth: 166
                            value: backend.draft.lockScreen.displayOff
                            changed: value !== backend.saved.lockScreen.displayOff
                            choices: page.choices.durations(page.choices.lockScreenSteps, value)
                            onChosen: function(seconds) { backend.setLockScreenDisplayOff(seconds) }
                        }
                    }
                    Rule {}
                    Preference {
                        title: qsTr("Let apps keep this machine awake")
                        note: qsTr("Pause idle timers for videos and calls. See Awake for app requests.")
                        glyph: "video"
                        Toggle {
                            objectName: "appsKeepAwake"
                            hint: qsTr("Let apps keep this machine awake")
                            on: backend.draft.options.appsKeepAwake
                            onChosen: function(v) { backend.setAppsKeepAwake(v) }
                        }
                    }
                    Rule {}
                    Preference {
                        title: qsTr("Restart the shell when needed")
                        note: qsTr("Applies lock screen and service updates. This preference saves immediately.")
                        glyph: "refresh"
                        Toggle {
                            objectName: "restartShellOption"
                            hint: qsTr("Restart the shell when needed")
                            on: backend.restartShell
                            onChosen: function(v) { backend.setRestartShell(v) }
                        }
                    }
                    Rule {}
                    Preference {
                        title: qsTr("Plan artwork")
                        note: qsTr("Show a neon skyline for the active plan.")
                        glyph: "image"
                        Toggle {
                            objectName: "artwork"
                            hint: qsTr("Show plan artwork")
                            on: page.artwork
                            onChosen: function(v) { page.artworkChosen(v) }
                        }
                    }
                    Rule {}
                    Preference {
                        title: qsTr("Idle service")
                        note: backend.serviceEnabled ? qsTr("OmaPower handles idle timers for the active plan.")
                            : backend.serviceInstalled ? qsTr("Installed but disabled.") : qsTr("Install to take over idle timers from Omarchy.")
                        glyph: "activity"
                        Label {
                            visible: backend.serviceEnabled
                            text: qsTr("Enabled")
                            color: Ui.green(theme)
                        }
                        Pill {
                            kind: backend.serviceEnabled ? "ghost" : "filled"
                            text: backend.serviceEnabled ? qsTr("Reinstall") : qsTr("Install service")
                            enabled: !backend.busy
                            onClicked: backend.installService()
                        }
                    }
                }
            }
        }
    }
}
