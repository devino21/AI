import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "ui.js" as Ui

// Only visible delegates are instantiated, even for hundreds of requests.
ColumnLayout {
    id: page
    signal settingsRequested()
    readonly property bool allowed: backend.saved.options.appsKeepAwake
    readonly property int count: backend.inhibitors.length
    readonly property bool held: backend.serviceEnabled && allowed && count > 0
    property string lastCheck
    spacing: 16
    Connections {
        target: backend
        function onIdleChanged() {
            if (!backend.readingIdle)
                page.lastCheck = backend.idleError ? "" : new Date().toLocaleTimeString(Qt.locale(), Locale.ShortFormat)
        }
    }

    RowLayout {
        Layout.topMargin: 18
        Layout.fillWidth: true
        Label { text: qsTr("What’s keeping this machine awake?"); font.pixelSize: 22; font.weight: Font.Bold; Layout.fillWidth: true }
        Pill {
            text: qsTr("Refresh")
            objectName: "refreshIdle"
            glyph: "refresh"
            kind: "ghost"
            enabled: !backend.readingIdle
            onClicked: backend.refreshIdle()
        }
    }
    Callout {
        Layout.fillWidth: true
        icon: backend.stayAwake ? "coffee" : page.held ? "pause" : "info"
        tint: backend.stayAwake || page.held ? Ui.accent(theme) : Ui.dim(theme)
        text: !backend.serviceEnabled ? qsTr("OmaPower’s idle service is disabled. Enable it in System to see requests.")
            : backend.stayAwake ? qsTr("Stay awake is on. Turning it off allows idle timers to resume when apps release their requests.")
            : !page.allowed ? qsTr("This machine ignores app requests. Change this preference in System.")
            : page.held ? qsTr("Apps are pausing idle timers. Timers resume when the last request ends.")
            : qsTr("This list shows apps that ask the screensaver service to pause idle timers.")
        Pill {
            text: backend.stayAwake ? qsTr("Turn off Stay awake") : qsTr("System settings")
            kind: "ghost"
            onClicked: backend.stayAwake ? backend.setStayAwake(false) : page.settingsRequested()
        }
    }
    RowLayout {
        Layout.fillWidth: true
        Label { text: qsTr("App requests"); font.weight: Font.DemiBold; font.pixelSize: 16 }
        Label { text: page.count.toLocaleString(Qt.locale(), 'f', 0); color: Ui.accent(theme); font.weight: Font.Bold }
        Item { Layout.fillWidth: true }
        Label {
            color: Ui.dim(theme)
            text: backend.readingIdle ? qsTr("Refreshing…")
                : page.lastCheck ? qsTr("Checked at %1").arg(page.lastCheck) : ""
            font.pixelSize: 12
        }
    }
    Rectangle {
        Layout.fillHeight: true
        Layout.fillWidth: true
        Layout.bottomMargin: 18
        color: Ui.card(theme)
        radius: 12
        border.color: Ui.line(theme)
        ColumnLayout {
            visible: page.count === 0
            anchors.centerIn: parent
            width: parent.width - 50
            spacing: 14
            Icon {
                Layout.alignment: Qt.AlignHCenter
                name: backend.idleError ? "alert" : "circle"
                color: backend.idleError ? Ui.hint(theme) : Ui.green(theme)
                size: 31
            }
            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: backend.readingIdle ? qsTr("Checking app requests…")
                    : backend.idleError || qsTr("No apps are requesting extra awake time.")
                textFormat: Text.PlainText
                font.pixelSize: 15
                wrapMode: Text.Wrap
            }
        }
        ListView {
            id: list
            objectName: "awakeList"
            anchors.fill: parent
            anchors.margins: 6
            clip: true
            model: backend.inhibitors
            boundsBehavior: Flickable.StopAtBounds
            activeFocusOnTab: count > 0
            ScrollBar.vertical: ScrollBar {
                id: handle
                policy: list.count > 0 && list.contentHeight > list.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
                padding: 2
                background: Item {}
                contentItem: Rectangle {
                    implicitWidth: 6
                    radius: 3
                    color: handle.pressed || handle.hovered ? Ui.accent(theme) : Ui.edge(theme)
                }
            }
            delegate: Item {
                required property var modelData
                required property int index
                width: list.width - 12
                height: Math.max(60, body.implicitHeight + 20)
                Rectangle { visible: parent.index > 0; width: parent.width; height: 1; color: Ui.line(theme) }
                RowLayout {
                    id: body
                    anchors.centerIn: parent
                    width: parent.width - 26
                    spacing: 14
                    Icon { name: "video"; size: 19; color: Ui.accent(theme) }
                    ColumnLayout {
                        Layout.fillWidth: true
                        Label {
                            Layout.fillWidth: true
                            font.weight: Font.DemiBold
                            font.pixelSize: 14
                            text: modelData.app || qsTr("Unnamed app")
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                        }
                        Label {
                            Layout.fillWidth: true
                            color: Ui.dim(theme)
                            text: modelData.reason || qsTr("No reason supplied")
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                        }
                    }
                    Label {
                        text: page.held ? qsTr("Active") : qsTr("Ignored")
                        color: page.held ? Ui.green(theme) : Ui.dim(theme)
                        font.pixelSize: 12
                    }
                }
            }
        }
    }
}
