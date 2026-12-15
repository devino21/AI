import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "ui.js" as Ui

AbstractButton {
    id: button
    property string glyph
    property string hint
    property string kind: "soft"
    property int size: 13
    property color tint: Ui.accent(theme)
    readonly property color ink: kind === "filled" ? Ui.onAccent(theme)
        : kind === "ghost" || kind === "bare" ? (hovered ? Ui.accent(theme) : Ui.ink(theme)) : tint

    implicitHeight: 33
    implicitWidth: text === "" ? implicitHeight : body.implicitWidth + (kind === "link" ? 4 : 24)
    focusPolicy: Qt.StrongFocus
    hoverEnabled: true
    opacity: enabled ? 1 : 0.5
    Accessible.name: hint || text
    ToolTip.visible: hovered && hint !== ""
    ToolTip.delay: 450
    ToolTip.text: hint

    contentItem: Item {
        RowLayout {
            id: body
            anchors.centerIn: parent
            spacing: 6
            Icon { name: button.glyph; visible: name !== ""; size: button.size + 3; color: button.ink }
            Label {
                visible: button.text !== ""
                text: button.text
                textFormat: Text.PlainText
                font.pixelSize: button.size
                font.weight: Font.DemiBold
                color: button.ink
            }
        }
    }
    background: Rectangle {
        radius: 7
        color: button.kind === "filled" ? (button.hovered ? Qt.lighter(button.tint, 1.12) : button.tint)
             : Ui.alpha(button.tint, button.down ? 0.23 : button.hovered ? 0.15 : button.kind === "soft" ? 0.09 : 0)
        border.width: button.visualFocus ? 2 : button.kind === "bare" || button.kind === "link" ? 0 : 1
        border.color: button.visualFocus ? Ui.accent(theme) : button.kind === "ghost" && !button.hovered
                      ? Ui.edge(theme) : Ui.alpha(button.tint, 0.44)
        Behavior on color { ColorAnimation { duration: 100 } }
    }
}
