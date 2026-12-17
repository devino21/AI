import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// A slider bound to a setting, with its value written beside it. Moving it
// reports each whole step; the setting is followed again once it is let go.
RowLayout {
    id: control

    property real value
    property real from: 0
    property real to: 100
    property real stepSize: 1
    property string valueText
    signal moved(real value)

    spacing: 10

    Slider {
        id: slider
        Layout.preferredWidth: 180
        from: control.from
        to: control.to
        stepSize: control.stepSize
        snapMode: Slider.SnapAlways
        Material.accent: theme.accent
        focusPolicy: Qt.StrongFocus
        onMoved: control.moved(value)

        Binding on value {
            value: control.value
            when: !slider.pressed
            restoreMode: Binding.RestoreNone
        }
    }

    Label {
        Layout.preferredWidth: 64
        text: control.valueText
        horizontalAlignment: Text.AlignRight
        font.features: { "tnum": 1 }
    }
}
