import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.Commons
import qs.Commons as Commons
import qs.Ui
import "WinDockModel.js" as WinDockModel

// The previews of an app's windows, as the Windows 11 taskbar shows them: a
// live thumbnail of each window under its icon and title, inward of the dock
// and centered on the app. A click brings that window forward, a middle click
// or the close button closes it. An app with no windows, or with previews
// turned off, shows only its name.
//
// It lives in the dock's own layer surface, like the dock's menus, so it
// slides and hides with the dock and needs no popup of its own.
BorderSurface {
  id: card

  property var dockWindow: null

  readonly property var dock: dockWindow ? dockWindow.dock : null
  readonly property var settings: dockWindow ? dockWindow.settings : WinDockModel.normalizeSettings({})
  readonly property var item: dock && dockWindow && dockWindow.previewKey ? dock.itemFor(dockWindow.previewKey) : null
  readonly property var windows: item ? item.windows : []
  readonly property bool thumbnails: settings.previews && windows.length > 0
  readonly property bool hovered: cardHover.hovered
  readonly property bool vertical: !!dockWindow && dockWindow.vertical

  readonly property int borders: Style.normalBorderWidth * 2
  readonly property int tilePad: dockWindow ? dockWindow.previewTilePad : Style.spacing.md
  readonly property int tileGap: Style.spacing.xs
  readonly property int headerHeight: dockWindow ? dockWindow.previewHeaderHeight : 20
  // The room along the dock, where the thumbnails line up, less the card's
  // own edges.
  readonly property real available: !dockWindow ? 0
    : (vertical ? dockWindow.height : dockWindow.width) - dockWindow.gap * 2 - padding * 2 - borders
  readonly property var fit: WinDockModel.fitPreviews(windows.length, dockWindow ? dockWindow.previewTileWidth : 228, available, tileGap)
  readonly property int tileWidth: fit.width
  readonly property int tileHeight: dockWindow ? dockWindow.previewTileHeight(tileWidth) : 160
  readonly property var shownWindows: windows.slice(0, fit.shown)
  readonly property int hiddenCount: windows.length - shownWindows.length

  readonly property real tilesLength: shownWindows.length * tileWidth + Math.max(0, shownWindows.length - 1) * tileGap

  Commons.Translations { id: strings; directory: Qt.resolvedUrl("i18n") }

  visible: !!dockWindow && dockWindow.previewShown && !!item
  padding: thumbnails ? Style.spacing.xs : Style.spacing.xs
  width: (thumbnails ? (vertical ? tileWidth : tilesLength) : nameLabel.implicitWidth + Style.spacing.controlPaddingX * 2) + padding * 2 + borders
  height: (thumbnails ? (vertical ? tilesLength : tileHeight) : nameLabel.implicitHeight + Style.spacing.controlPaddingY * 2) + padding * 2 + borders
  x: dockWindow ? dockWindow.popupX(dockWindow.previewSlot, card) : 0
  y: dockWindow ? dockWindow.popupY(dockWindow.previewSlot, card) : 0
  radius: Style.cornerRadius
  color: Commons.Color.popups.background
  borderSpec: Border.surfaceSpec("popups", "border", Commons.Color.popups.border, Style.normalBorderWidth)

  // Fades in when it first shows; moving between apps changes it in place.
  opacity: 0
  scale: 0.97
  transformOrigin: !dockWindow ? Item.Bottom : dockWindow.popOrigin

  onVisibleChanged: {
    if (visible) {
      entrance.restart()
    } else {
      entrance.stop()
      opacity = 0
      scale = 0.97
    }
  }

  ParallelAnimation {
    id: entrance
    NumberAnimation { target: card; property: "opacity"; to: 1; duration: Style.duration(150); easing.type: Easing.OutCubic }
    NumberAnimation { target: card; property: "scale"; to: 1; duration: Style.duration(150); easing.type: Easing.Bezier; easing.bezierCurve: Style.easeOut }
  }

  HoverHandler {
    id: cardHover
    onHoveredChanged: {
      if (!hovered && card.dockWindow) card.dockWindow.leaveCard()
    }
  }

  Text {
    id: nameLabel
    visible: !card.thumbnails
    x: card.contentLeftInset + Style.spacing.controlPaddingX
    y: card.contentTopInset + Style.spacing.controlPaddingY
    textFormat: Text.PlainText
    text: card.dock && card.item ? card.dock.nameFor(card.item) : ""
    color: Commons.Color.popups.text
    font.family: Style.font.family
    font.pixelSize: Style.font.body
  }

  Grid {
    id: tiles
    visible: card.thumbnails
    x: card.contentLeftInset
    y: card.contentTopInset
    columns: card.vertical ? 1 : Math.max(1, card.shownWindows.length)
    spacing: card.tileGap

    Repeater {
      model: card.thumbnails ? card.shownWindows : []

      delegate: PreviewTile {}
    }
  }

  // More windows than fit along the dock: says how many more, and the dock's
  // click still steps through every one of them.
  Rectangle {
    visible: card.thumbnails && card.hiddenCount > 0
    anchors.right: card.vertical ? undefined : parent.right
    anchors.bottom: parent.bottom
    anchors.horizontalCenter: card.vertical ? parent.horizontalCenter : undefined
    anchors.margins: card.contentRightInset + Style.spacing.sm
    width: moreLabel.implicitWidth + Style.spacing.sm * 2
    height: moreLabel.implicitHeight + Style.spacing.xxs * 2
    radius: height / 2
    color: Util.alpha(Commons.Color.popups.background, 0.9)

    Text {
      id: moreLabel
      anchors.centerIn: parent
      textFormat: Text.PlainText
      text: strings.tn("preview.more", card.hiddenCount).arg(Commons.I18n.formatNumber(card.hiddenCount))
      color: Commons.Color.popups.text
      font.family: Style.font.family
      font.pixelSize: Style.font.caption
    }
  }

  component PreviewTile: Item {
    id: tile

    required property var modelData
    readonly property var toplevel: modelData ? modelData.toplevel : null
    readonly property bool minimized: !!modelData && modelData.minimized
    readonly property bool hovered: tileMouse.containsMouse || closeMouse.containsMouse
    readonly property int innerWidth: card.tileWidth - card.tilePad * 2

    width: card.tileWidth
    height: card.tileHeight

    Rectangle {
      anchors.fill: parent
      radius: Math.min(8, Math.max(Style.cornerRadius, 4))
      color: tileMouse.pressed ? Util.alpha(Commons.Color.popups.text, 0.06)
        : tile.hovered ? Util.alpha(Commons.Color.popups.text, 0.11)
        : "transparent"

      Behavior on color { ColorAnimation { duration: Style.duration(90); easing.type: Easing.OutCubic } }
    }

    MouseArea {
      id: tileMouse
      anchors.fill: parent
      hoverEnabled: true
      cursorShape: Qt.PointingHandCursor
      acceptedButtons: Qt.LeftButton | Qt.MiddleButton
      onClicked: function(event) {
        if (!card.dock) return
        if (event.button === Qt.MiddleButton) {
          card.dock.closeWindow(tile.modelData)
          return
        }
        card.dock.bringForward(tile.modelData)
        card.dockWindow.closePreviews()
      }
    }

    // The app's icon and the window's title, and the close button while the
    // pointer is on the window.
    Item {
      id: header
      x: card.tilePad
      y: card.tilePad
      width: tile.innerWidth
      height: card.headerHeight

      Image {
        id: headerIcon
        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
        width: Math.round(card.headerHeight * 0.8)
        height: width
        sourceSize: Qt.size(width * 2, height * 2)
        source: card.dock && card.item ? card.dock.iconFor(card.item) : ""
        fillMode: Image.PreserveAspectFit
        asynchronous: true
        smooth: true
        mipmap: true
      }

      Text {
        anchors.left: headerIcon.right
        anchors.leftMargin: Style.spacing.md
        anchors.right: closeButton.visible ? closeButton.left : parent.right
        anchors.rightMargin: Style.spacing.sm
        anchors.verticalCenter: parent.verticalCenter
        textFormat: Text.PlainText
        text: tile.toplevel ? String(tile.toplevel.title || (card.dock ? card.dock.nameFor(card.item) : "")) : ""
        elide: Text.ElideRight
        maximumLineCount: 1
        color: Commons.Color.popups.text
        font.family: Style.font.family
        font.pixelSize: Style.font.body
      }

      // Windows 11's close button: red under the pointer, with a white cross.
      Rectangle {
        id: closeButton
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        width: card.headerHeight
        height: card.headerHeight
        radius: Math.min(4, Math.max(Style.cornerRadius, 2))
        visible: tile.hovered
        color: closeMouse.pressed ? "#A52A1F" : closeMouse.containsMouse ? "#C42B1C" : "transparent"

        Repeater {
          model: [45, -45]

          delegate: Rectangle {
            required property var modelData
            anchors.centerIn: parent
            width: Math.round(card.headerHeight * 0.5)
            height: Math.max(1, Math.round(card.headerHeight / 14))
            radius: height / 2
            rotation: modelData
            antialiasing: true
            color: closeMouse.containsMouse ? "#FFFFFF" : Commons.Color.popups.text
          }
        }

        MouseArea {
          id: closeMouse
          anchors.fill: parent
          hoverEnabled: true
          cursorShape: Qt.PointingHandCursor
          onClicked: if (card.dock) card.dock.closeWindow(tile.modelData)
        }
      }
    }

    // The window itself, live, fitted into its frame. A window the compositor
    // can't hand over yet, such as one still opening, shows its app's icon.
    Item {
      id: frame
      x: card.tilePad
      y: header.y + header.height + Style.spacing.sm
      width: tile.innerWidth
      height: WinDockModel.previewHeight(tile.innerWidth)

      ScreencopyView {
        id: shot
        anchors.centerIn: parent
        captureSource: card.visible ? tile.toplevel : null
        live: card.visible
        paintCursor: false
        constraintSize: Qt.size(frame.width, frame.height)
        width: implicitWidth
        height: implicitHeight
        opacity: tile.minimized ? 0.7 : 1
      }

      Image {
        anchors.centerIn: parent
        visible: !shot.hasContent
        width: Math.round(frame.height * 0.42)
        height: width
        sourceSize: Qt.size(width * 2, height * 2)
        source: card.dock && card.item ? card.dock.iconFor(card.item) : ""
        fillMode: Image.PreserveAspectFit
        asynchronous: true
        smooth: true
        mipmap: true
        opacity: 0.85
      }

      // A minimized window says so, since it is not where it was.
      Rectangle {
        visible: tile.minimized
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Style.spacing.sm
        width: minimizedLabel.implicitWidth + Style.spacing.md * 2
        height: minimizedLabel.implicitHeight + Style.spacing.xxs * 2
        radius: height / 2
        color: Util.alpha(Commons.Color.popups.background, 0.88)

        Text {
          id: minimizedLabel
          anchors.centerIn: parent
          textFormat: Text.PlainText
          text: strings.t("preview.minimized")
          color: Commons.Color.popups.text
          font.family: Style.font.family
          font.pixelSize: Style.font.caption
        }
      }
    }
  }
}
