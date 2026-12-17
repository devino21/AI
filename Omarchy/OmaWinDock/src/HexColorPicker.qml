import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "plugin/WinDockModel.js" as Rules

// A honeycomb of colors to pick from, as Office's and Paint's color pickers
// lay them out: white at the center, the hue going round, each ring darker
// from pastel through pure to deep, a row of grays beneath, and a box to type
// an exact #RRGGBB. Picking reports the color at once, so the dock and the
// sample show it while the picker is still open.
ColumnLayout {
    id: picker

    property string value: "#4CC2FF"
    property int rings: 6
    signal picked(string color)

    spacing: 12

    // The picker's cells, as { x, y, color } centers in the canvas.
    readonly property real cellRadius: 12
    readonly property real cellWidth: Math.sqrt(3) * cellRadius
    readonly property var cells: {
        const out = []
        const comb = Rules.honeycomb(rings)
        const cx = (2 * rings + 1) * cellWidth / 2
        const cy = rings * 1.5 * cellRadius + cellRadius
        for (const cell of comb)
            out.push({ x: cx + cellWidth * (cell.q + cell.r / 2), y: cy + 1.5 * cellRadius * cell.r, color: cell.color })
        // The grays sit in a row of their own under the honeycomb.
        const grays = Rules.grays(2 * rings + 1)
        const gy = cy + rings * 1.5 * cellRadius + cellRadius * 2.6
        for (let i = 0; i < grays.length; i++)
            out.push({ x: cellWidth / 2 + i * cellWidth, y: gy, color: grays[i] })
        return out
    }
    property int hoveredCell: -1

    // For tests and the keyboard: the number of cells, and picking one by
    // its place.
    function cellCount() { return cells.length }
    function pickCell(index) {
        if (index >= 0 && index < cells.length) picker.picked(cells[index].color)
    }

    function cellAt(x, y) {
        let best = -1, bestDistance = cellRadius * 0.95
        for (let i = 0; i < cells.length; i++) {
            const d = Math.hypot(cells[i].x - x, cells[i].y - y)
            if (d < bestDistance) {
                best = i
                bestDistance = d
            }
        }
        return best
    }

    Canvas {
        id: canvas
        objectName: "honeycomb"
        Layout.alignment: Qt.AlignHCenter
        implicitWidth: Math.ceil((2 * picker.rings + 1) * picker.cellWidth) + 2
        implicitHeight: Math.ceil(picker.cells.length ? picker.cells[picker.cells.length - 1].y + picker.cellRadius + 2 : 0)

        function hexagon(ctx, x, y, radius) {
            ctx.beginPath()
            for (let i = 0; i < 6; i++) {
                const angle = Math.PI / 180 * (60 * i - 30)
                const px = x + radius * Math.cos(angle), py = y + radius * Math.sin(angle)
                if (i === 0) ctx.moveTo(px, py)
                else ctx.lineTo(px, py)
            }
            ctx.closePath()
        }

        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            const selected = String(picker.value).toUpperCase()
            let selectedIndex = -1
            for (let i = 0; i < picker.cells.length; i++) {
                const cell = picker.cells[i]
                hexagon(ctx, cell.x, cell.y, picker.cellRadius - 0.6)
                ctx.fillStyle = cell.color
                ctx.fill()
                if (cell.color === selected) selectedIndex = i
            }
            // The cell under the pointer, then the chosen one, outlined in the
            // window's colors so the ring reads on any cell.
            for (const index of [picker.hoveredCell, selectedIndex]) {
                if (index < 0) continue
                const cell = picker.cells[index]
                hexagon(ctx, cell.x, cell.y, picker.cellRadius - 1.5)
                ctx.lineWidth = index === selectedIndex ? 3 : 2
                ctx.strokeStyle = String(theme.background)
                ctx.stroke()
                hexagon(ctx, cell.x, cell.y, picker.cellRadius + 0.2)
                ctx.lineWidth = 1.5
                ctx.strokeStyle = String(theme.foreground)
                ctx.stroke()
            }
        }

        Connections {
            target: picker
            function onValueChanged() { canvas.requestPaint() }
            function onHoveredCellChanged() { canvas.requestPaint() }
            function onCellsChanged() { canvas.requestPaint() }
        }
        Connections {
            target: theme
            function onChanged() { canvas.requestPaint() }
        }

        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: picker.hoveredCell >= 0 ? Qt.PointingHandCursor : Qt.ArrowCursor
            onPositionChanged: function(mouse) { picker.hoveredCell = picker.cellAt(mouse.x, mouse.y) }
            onExited: picker.hoveredCell = -1
            onClicked: function(mouse) { picker.pickCell(picker.cellAt(mouse.x, mouse.y)) }
        }
    }

    // The color chosen, and its value to read or type.
    RowLayout {
        Layout.fillWidth: true
        spacing: 10

        Rectangle {
            Layout.preferredWidth: 36
            Layout.preferredHeight: 36
            radius: Math.min(6, theme.radius)
            color: picker.value
            border.width: 1
            border.color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.25)
        }

        TextField {
            id: hexField
            objectName: "hexField"
            Layout.fillWidth: true
            placeholderText: qsTr("Hex color")
            text: picker.value
            inputMethodHints: Qt.ImhNoPredictiveText
            validator: RegularExpressionValidator { regularExpression: /#?[0-9A-Fa-f]{0,6}/ }
            Material.accent: theme.accent
            Material.roundedScale: theme.radius
            // A whole color, typed with or without its #, picks it.
            onTextEdited: {
                const hex = text.charAt(0) === "#" ? text : "#" + text
                if (/^#[0-9A-Fa-f]{6}$/.test(hex)) picker.picked(hex.toUpperCase())
            }
            onEditingFinished: text = Qt.binding(function() { return picker.value })
        }
    }
}
