import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// A switch bound to a setting: it shows the setting's value, and a flip
// changes the setting rather than the switch, so the two never disagree.
Switch {
    id: control

    property bool value
    signal flipped(bool value)

    Material.accent: theme.accent
    focusPolicy: Qt.StrongFocus
    checked: value
    onToggled: {
        flipped(checked)
        checked = Qt.binding(function() { return control.value })
    }
}
