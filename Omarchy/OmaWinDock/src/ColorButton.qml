import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// A color setting: its swatch, which opens the honeycomb picker beside it.
// value is #RRGGBB, or empty for the theme's color when themeLabel offers
// that; picking reports the new value at once.
Button {
    id: button

    property string value
    // The color shown while value is empty: the theme's.
    property color themeColor: theme.accent
    property string themeLabel
    property string title
    signal picked(string value)

    readonly property color shown: value ? value : themeColor

    flat: true
    focusPolicy: Qt.StrongFocus
    Material.roundedScale: theme.radius
    implicitWidth: row.implicitWidth + 24
    onClicked: popup.opened ? popup.close() : popup.open()

    function openPicker() { popup.open() }

    contentItem: RowLayout {
        id: row
        spacing: 8

        Rectangle {
            Layout.preferredWidth: 22
            Layout.preferredHeight: 22
            radius: 11
            color: button.shown
            border.width: 1
            border.color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.3)
        }

        Label {
            text: button.value ? button.value : button.themeLabel
            font.features: { "tnum": 1 }
        }
    }

    Popup {
        id: popup
        objectName: button.objectName + "Popup"
        y: button.height + 6
        x: Math.min(0, button.width - width)
        padding: 16
        // Kept inside the window, whichever way it would overflow.
        margins: 12
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
        background: Rectangle {
            color: theme.background
            radius: Math.min(10, theme.radius)
            border.width: 1
            border.color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.18)
        }

        ColumnLayout {
            // A popup doesn't inherit the window's mirroring; its content opts in.
            LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
            LayoutMirroring.childrenInherit: true
            spacing: 12

            Label {
                text: button.title
                font.pixelSize: 14
                font.weight: Font.DemiBold
            }

            HexColorPicker {
                objectName: button.objectName + "Picker"
                value: String(button.shown).toUpperCase().replace(/^#FF([0-9A-F]{6})$/, "#$1")
                onPicked: function(color) { button.picked(color) }
            }

            RowLayout {
                Layout.fillWidth: true

                Button {
                    visible: button.themeLabel.length > 0
                    text: button.themeLabel
                    flat: true
                    enabled: button.value.length > 0
                    Material.roundedScale: theme.radius
                    onClicked: button.picked("")
                }

                Item { Layout.fillWidth: true }

                Button {
                    text: qsTr("Done")
                    highlighted: true
                    Material.accent: theme.accent
                    Material.roundedScale: theme.radius
                    onClicked: popup.close()
                    contentItem: Label {
                        text: qsTr("Done")
                        color: theme.accentForeground
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }
        }
    }
}
