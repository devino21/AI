import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// A drop-down bound to a setting. options is a list of { value, text };
// picking one reports its value, and the box goes on showing the setting.
ComboBox {
    id: control

    property string value
    property var options: []
    signal chosen(string value)

    // The option showing the setting, found in options itself rather than
    // through indexOfValue(), which knows nothing until the model has loaded
    // and so would leave a binding on its first answer.
    function indexFor(wanted) {
        for (let i = 0; i < options.length; i++) {
            if (options[i].value === wanted) return i
        }
        return 0
    }

    implicitWidth: 264
    Material.roundedScale: theme.radius
    Material.accent: theme.accent
    focusPolicy: Qt.StrongFocus
    model: options
    textRole: "text"
    valueRole: "value"
    currentIndex: indexFor(value)
    onActivated: function(index) {
        chosen(options[index].value)
        currentIndex = Qt.binding(function() { return control.indexFor(control.value) })
    }
}
