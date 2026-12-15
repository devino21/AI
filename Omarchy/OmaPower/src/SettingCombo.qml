import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "ui.js" as Ui

// A compact drop-down over [{ value, text }] that shows `value` and reports a
// choice. It never keeps a choice of its own: the backend's draft is what it
// shows, so Cancel and a plan switch move it back.
//
// Material's own combo box is a 56 px text field whose list overlays it in
// 48 px rows; this one is a 30 px rounded box whose list opens below it,
// Windows style, in rows 26 px apart, so a list of timeouts fits.
ComboBox {
    id: combo

    property var choices: []
    property bool changed: false
    property var value
    signal chosen(var value)

    // The window's height, which the list never grows past.
    readonly property real windowHeight: Window.height

    function indexFor(list, wanted) {
        for (let i = 0; i < list.length; i++) {
            if (list[i].value === wanted) return i
        }
        return -1
    }

    model: choices
    textRole: "text"
    valueRole: "value"
    currentIndex: indexFor(choices, value)

    implicitWidth: 190
    implicitHeight: 33
    Layout.preferredWidth: 190
    Layout.minimumWidth: 150
    leftPadding: mirrored ? 28 : 10
    rightPadding: mirrored ? 10 : 28
    font.pixelSize: 13

    focusPolicy: Qt.StrongFocus
    onActivated: function(index) {
        if (index >= 0 && index < choices.length) combo.chosen(choices[index].value)
        // Activating set currentIndex itself, which ends the binding above.
        combo.currentIndex = Qt.binding(function() { return combo.indexFor(combo.choices, combo.value) })
    }

    contentItem: Label {
        text: combo.displayText
        font: combo.font
        color: combo.enabled ? Ui.ink(theme) : Ui.dim(theme)
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        textFormat: Text.PlainText
    }

    // Placed by x, which mirroring doesn't flip, so it flips itself.
    indicator: Label {
        x: combo.mirrored ? 9 : combo.width - width - 9
        y: (combo.height - height) / 2
        text: "▾"
        font.pixelSize: 16
        color: combo.popup.visible ? Ui.accent(theme) : (combo.enabled ? Ui.ink(theme) : Ui.dim(theme))
    }

    background: Rectangle {
        radius: 7
        color: combo.down || combo.popup.visible ? Ui.alpha(Ui.accent(theme), 0.16)
             : combo.hovered ? Ui.mix(Ui.field(theme), Ui.accent(theme), 0.09) : Ui.field(theme)
        border.width: combo.visualFocus || combo.popup.visible ? 2 : 1
        border.color: combo.visualFocus || combo.popup.visible || combo.changed ? Ui.accent(theme) : Ui.edge(theme)
        Behavior on color { ColorAnimation { duration: 100 } }
    }

    delegate: ItemDelegate {
        id: row
        required property var modelData
        required property int index

        width: ListView.view.width
        implicitHeight: 26
        padding: 0
        leftPadding: 10
        rightPadding: 10
        text: modelData.text
        font: combo.font
        highlighted: combo.highlightedIndex === index
        hoverEnabled: combo.hoverEnabled

        contentItem: Label {
            text: row.text
            font: row.font
            color: row.index === combo.currentIndex ? Ui.accent(theme) : Ui.ink(theme)
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            textFormat: Text.PlainText
        }
        background: Rectangle {
            radius: 7
            color: row.highlighted ? Ui.alpha(Ui.accent(theme), 0.18) : "transparent"
        }
    }

    popup: Popup {
        y: combo.height + 4
        width: combo.width
        // As tall as the list, never past the window: the margins keep it
        // inside, moving it up when there's no room below.
        height: Math.min(contentItem.implicitHeight + topPadding + bottomPadding,
                         combo.windowHeight - topMargin - bottomMargin)
        topMargin: 6
        bottomMargin: 6
        padding: 4

        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: combo.popup.visible ? combo.delegateModel : null
            currentIndex: combo.highlightedIndex
            highlightMoveDuration: 0
            // A popup doesn't inherit the window's mirroring.
            LayoutMirroring.enabled: combo.mirrored
            LayoutMirroring.childrenInherit: true
            ScrollIndicator.vertical: ScrollIndicator { }
        }

        background: Item {
            Rectangle {
                anchors.fill: parent
                anchors.topMargin: 4
                anchors.bottomMargin: -4
                radius: 12
                color: Qt.rgba(0, 0, 0, theme.light ? 0.12 : 0.35)
            }
            Rectangle {
                anchors.fill: parent
                radius: 12
                color: Ui.card(theme)
                border.width: 1
                border.color: Ui.line(theme)
            }
        }
    }
}
