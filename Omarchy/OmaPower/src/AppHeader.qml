import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "ui.js" as Ui

Rectangle {
    id: bar
    required property int current
    signal selected(int page)
    readonly property bool narrow: width < 920

    implicitHeight: narrow ? 55 : 62
    color: Ui.sunken(theme)
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Ui.line(theme) }
    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: bar.narrow ? 12 : 20
        anchors.rightMargin: bar.narrow ? 14 : 21
        spacing: bar.narrow ? 12 : 17
        RowLayout {
            spacing: 5
            Image { source: "qrc:/omapower.svg"; sourceSize: Qt.size(36, 36) }
            Label {
                visible: !bar.narrow
                text: "OmaPower"
                font.pixelSize: 17
                font.weight: Font.Bold
            }
        }
        Rectangle { implicitHeight: 22; implicitWidth: 1; color: Ui.line(theme) }
        Repeater {
            model: [["layers", qsTr("Plans")], ["tune", qsTr("Plan settings")],
                    ["cog", qsTr("System")], ["coffee", qsTr("Awake")]]
            delegate: AbstractButton {
                id: tab
                required property var modelData
                required property int index
                readonly property bool selected: bar.current === index
                objectName: "nav-" + index
                text: modelData[1]
                implicitWidth: tabBody.implicitWidth + 5
                Layout.fillHeight: true
                hoverEnabled: true
                focusPolicy: Qt.StrongFocus
                Accessible.role: Accessible.PageTab
                Accessible.selected: selected
                onClicked: bar.selected(index)
                background: Rectangle {
                    color: "transparent"
                    border.width: tab.visualFocus ? 1 : 0
                    border.color: Ui.accent(theme)
                    Rectangle {
                        visible: tab.selected
                        height: 3
                        radius: 1
                        color: Ui.accent(theme)
                        anchors.bottom: parent.bottom
                        width: parent.width
                    }
                }
                contentItem: Item {
                    RowLayout {
                        id: tabBody
                        anchors.centerIn: parent
                        spacing: 6
                        Icon { name: tab.modelData[0]; size: 16; color: tabLabel.color }
                        Label {
                            id: tabLabel
                            text: tab.text
                            font.pixelSize: 13
                            font.weight: tab.selected ? Font.DemiBold : Font.Medium
                            color: tab.selected ? Ui.accent(theme) : tab.hovered ? Ui.ink(theme) : Ui.dim(theme)
                        }
                    }
                }
            }
        }
        Item { Layout.fillWidth: true }
        RowLayout {
            visible: !bar.narrow
            spacing: 6
            Icon { name: backend.laptop ? "laptop" : "desktop"; color: Ui.dim(theme) }
            Label {
                objectName: "hostname"
                text: backend.hostname
                textFormat: Text.PlainText
                color: Ui.dim(theme)
                Layout.maximumWidth: Math.min(132, Math.max(44, bar.width - 896))
                elide: Text.ElideRight
            }
        }
        RowLayout {
            spacing: 5
            Icon {
                name: backend.onBattery ? "battery" : "plug"
                color: backend.onBattery && backend.batteryPercent >= 0 && backend.batteryPercent <= 20 ? Ui.hint(theme) : Ui.green(theme)
                size: 18
            }
            Label {
                objectName: "source"
                text: {
                    var language = translator.language
                    var name = backend.onBattery ? qsTr("On battery") : qsTr("Plugged in")
                    if (backend.batteryPercent < 0) return name
                    return qsTr("%1%").arg(backend.batteryPercent.toLocaleString(Qt.locale(), 'f', 0))
                }
                Accessible.name: backend.onBattery ? qsTr("On battery") : qsTr("Plugged in")
                font.weight: Font.Medium
            }
        }
        Rectangle { implicitHeight: 22; implicitWidth: 1; color: Ui.line(theme) }
        Toggle {
            objectName: "stayAwake"
            text: qsTr("Stay awake")
            hint: qsTr("Pause or resume idle timers (Super + Ctrl + I)")
            on: backend.stayAwake
            onChosen: function(v) { backend.setStayAwake(v) }
        }
    }
}
