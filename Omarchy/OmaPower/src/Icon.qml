import QtQuick
import "glyphs.js" as Glyphs

// SVG paths are part of the binary. Rendering at device density keeps their
// stroke width consistent even without an icon font on the host.
Item {
    id: glyph
    property alias mirror: image.mirror
    property string name
    property int size: 16
    property color color: theme.foreground

    implicitWidth: size
    implicitHeight: size
    Image {
        id: image
        anchors.fill: parent
        sourceSize.width: glyph.size * 2
        sourceSize.height: glyph.size * 2
        fillMode: Image.PreserveAspectFit
        source: glyph.name === "" ? "" : "data:image/svg+xml," + encodeURIComponent(
            '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24" fill="none" stroke="'
            + glyph.color + '" stroke-width="1.85" stroke-linecap="round" stroke-linejoin="round">'
            + (Glyphs.icons[glyph.name] || "") + '</svg>')
    }
}
