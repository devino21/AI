import QtQuick
import QtQuick.Controls
import "plugin/WinDockModel.js" as Rules

// A sample of the dock as the settings make it, drawn by the same rules the
// dock uses: your pinned apps, one in focus, some open, one asking for
// attention. Point at an app to see its highlight and preview; click one to
// give it focus, and click it again to minimize it.
Rectangle {
    id: preview

    readonly property var settings: backend.settings
    readonly property string position: backend.position
    readonly property bool vertical: position === "left" || position === "right"
    readonly property int iconSize: settings.iconSize || 36
    readonly property int inset: Rules.iconInset(iconSize, 6)
    readonly property int slotSize: iconSize + inset * 2
    readonly property color lineColor: Rules.indicatorColor(settings, String(theme.accent), theme.light)
    readonly property color fg: theme.foreground
    readonly property color urgentColor: Rules.urgentColor(settings, String(theme.colors.red || "#E81123"))
    readonly property var shelfFill: Rules.shelfFill(settings, String(theme.background), String(lineColor))

    // The sample's state: which app has focus, which are open, and whether
    // the one asking for attention still is.
    property int focusedIndex: 1
    property var openApps: ({ 1: true, 2: true, 4: true })
    property bool attentionPending: true
    readonly property int urgentIndex: 4

    property int hoveredIndex: -1
    // Where the pointer last came onto the dock, for the magnifying wave.
    property int waveIndex: -1
    property int cardIndex: -1
    property Item cardSlot: null

    // Room for as many apps as fit along the dock's edge.
    readonly property int capacity: Math.max(2, Math.floor(((vertical ? height : width) - 40) / slotSize) - (settings.showAppsButton ? 1 : 0))
    readonly property var samples: {
        var apps = backend.previewApps || []
        var out = []
        for (let i = 0; i < apps.length && out.length < 8; i++) out.push(apps[i])
        var fallback = [qsTr("Files"), qsTr("Browser"), qsTr("Terminal"), qsTr("Editor"), qsTr("Music"), qsTr("Chat")]
        for (let j = 0; out.length < 6; j++) out.push({ id: "sample-" + j, name: fallback[j % fallback.length], icon: "" })
        return out.slice(0, capacity)
    }

    function isOpen(index) { return openApps[index] === true }
    function isUrgent(index) { return index === urgentIndex && attentionPending && settings.flashUrgent && isOpen(index) }

    function activate(index) {
        var open = Object.assign({}, openApps)
        if (index === focusedIndex && settings.clickToMinimize) {
            focusedIndex = -1
        } else {
            open[index] = true
            focusedIndex = index
            if (index === urgentIndex) attentionPending = false
        }
        openApps = open
        cardIndex = -1
    }

    function hover(index, slot) {
        hoveredIndex = index
        waveIndex = index
        if (cardIndex >= 0) {
            cardIndex = index
            cardSlot = slot
        } else {
            cardSlot = slot
            showTimer.restart()
        }
        hideTimer.stop()
    }

    function leave(index) {
        if (hoveredIndex === index) {
            hoveredIndex = -1
            waveIndex = -1
        }
        hideTimer.restart()
    }

    implicitHeight: 200
    radius: Math.min(10, theme.radius)
    clip: true
    border.width: 1
    border.color: Qt.rgba(fg.r, fg.g, fg.b, 0.08)
    gradient: Gradient {
        GradientStop { position: 0; color: Qt.tint(theme.background, Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.30)) }
        GradientStop { position: 1; color: Qt.tint(theme.background, Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.06)) }
    }

    Timer {
        id: showTimer
        interval: Math.max(1, preview.settings.previewDelay)
        onTriggered: if (preview.hoveredIndex >= 0) preview.cardIndex = preview.hoveredIndex
    }

    Timer {
        id: hideTimer
        interval: 220
        onTriggered: if (preview.hoveredIndex < 0) preview.cardIndex = -1
    }

    // A window on the sample desktop, so the dock has a scene to sit in.
    // It keeps clear of the dock, whichever edge the dock is on.
    Rectangle {
        width: Math.round(parent.width * (preview.vertical ? 0.5 : 0.42))
        height: Math.round(parent.height * (preview.vertical ? 0.62 : 0.44))
        anchors.centerIn: parent
        anchors.verticalCenterOffset: preview.position === "bottom" ? -Math.round(preview.slotSize / 2) - 6
            : preview.position === "top" ? Math.round(preview.slotSize / 2) + 6 : 0
        anchors.horizontalCenterOffset: preview.position === "left" ? Math.round(preview.slotSize / 2) + 6
            : preview.position === "right" ? -Math.round(preview.slotSize / 2) - 6 : 0
        radius: Math.min(6, theme.radius)
        color: theme.background
        border.width: 1
        border.color: Qt.rgba(preview.fg.r, preview.fg.g, preview.fg.b, 0.12)
        opacity: 0.85

        Column {
            anchors.fill: parent
            anchors.margins: 12
            spacing: 8
            Repeater {
                model: [0.7, 0.9, 0.5, 0.8]
                delegate: Rectangle {
                    required property var modelData
                    width: parent.width * modelData
                    height: 6
                    radius: 3
                    color: Qt.rgba(preview.fg.r, preview.fg.g, preview.fg.b, 0.12)
                }
            }
        }
    }

    // The dock's shelf, unless it is set to be clear.
    Rectangle {
        visible: backend.background !== "none"
        x: dock.x - (preview.vertical ? 0 : 3)
        y: dock.y - (preview.vertical ? 3 : 0)
        width: dock.width + (preview.vertical ? 0 : 6)
        height: dock.height + (preview.vertical ? 6 : 0)
        radius: Math.round(preview.slotSize * 0.2)
        color: Qt.rgba(preview.shelfFill[0], preview.shelfFill[1], preview.shelfFill[2], preview.shelfFill[3])
        border.width: 1
        border.color: Qt.rgba(preview.fg.r, preview.fg.g, preview.fg.b, 0.06)
    }

    // Like the dock, the strip keeps its order in every language.
    Grid {
        id: dock
        objectName: "sampleDock"
        LayoutMirroring.enabled: false
        LayoutMirroring.childrenInherit: true
        columns: preview.vertical ? 1 : count
        readonly property int count: sampleRepeater.count + (preview.settings.showAppsButton ? 1 : 0)
        readonly property bool start: preview.settings.alignment === "start"
        readonly property int margin: 10

        x: preview.position === "left" ? margin
            : preview.position === "right" ? preview.width - width - margin
            : start ? (Qt.application.layoutDirection === Qt.RightToLeft ? preview.width - width - margin * 2 : margin * 2)
            : Math.round((preview.width - width) / 2)
        y: preview.position === "top" ? margin
            : preview.position === "bottom" ? preview.height - height - margin
            : start ? margin * 2
            : Math.round((preview.height - height) / 2)

        Behavior on x { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
        Behavior on y { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }

        // The apps button: a grid of squares, as Omarchy's dock draws it.
        Item {
            visible: preview.settings.showAppsButton
            width: preview.slotSize
            height: preview.slotSize

            Grid {
                anchors.centerIn: parent
                columns: 3
                spacing: Math.round(preview.iconSize * 0.09)
                Repeater {
                    model: 9
                    delegate: Rectangle {
                        width: Math.round(preview.iconSize * 0.185)
                        height: width
                        radius: Math.max(1, Math.round(width * 0.2))
                        color: preview.fg
                    }
                }
            }
        }

        Repeater {
            id: sampleRepeater
            model: preview.samples

            delegate: Item {
                id: slot

                required property var modelData
                required property int index
                readonly property bool open: preview.isOpen(index)
                readonly property bool focused: preview.focusedIndex === index
                readonly property bool urgent: preview.isUrgent(index)
                readonly property bool hovered: mouse.containsMouse
                readonly property string effect: preview.settings.hoverEffect
                readonly property bool highlightStyle: effect === "highlight"
                readonly property int distance: preview.waveIndex < 0 ? -1 : Math.abs(index - preview.waveIndex)
                property real lift: Rules.hoverLift(effect, distance, preview.iconSize)
                Behavior on lift { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                property real flash: 0

                width: preview.slotSize
                height: preview.slotSize

                SequentialAnimation on flash {
                    running: slot.urgent
                    loops: Animation.Infinite
                    NumberAnimation { to: 1; duration: 420; easing.type: Easing.OutCubic }
                    NumberAnimation { to: 0.25; duration: 420; easing.type: Easing.OutCubic }
                    PauseAnimation { duration: 900 }
                }

                Rectangle {
                    anchors.fill: parent
                    anchors.margins: Math.max(1, Math.round(preview.inset / 4))
                    radius: Math.round(preview.slotSize * 0.16)
                    color: slot.urgent ? Qt.rgba(preview.urgentColor.r, preview.urgentColor.g, preview.urgentColor.b, 0.14 + 0.3 * slot.flash)
                        : !slot.highlightStyle ? "transparent"
                        : mouse.pressed ? Qt.rgba(preview.fg.r, preview.fg.g, preview.fg.b, 0.09)
                        : slot.hovered ? Qt.rgba(preview.fg.r, preview.fg.g, preview.fg.b, 0.15)
                        : slot.focused ? Qt.rgba(preview.fg.r, preview.fg.g, preview.fg.b, 0.08)
                        : "transparent"
                    Behavior on color { ColorAnimation { duration: 90 } }
                }

                Image {
                    id: icon
                    x: preview.inset
                    y: preview.inset
                    width: preview.iconSize
                    height: preview.iconSize
                    source: slot.modelData.icon ? "image://appicon/" + slot.modelData.icon : ""
                    sourceSize: Qt.size(preview.iconSize * 2, preview.iconSize * 2)
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    smooth: true
                    mipmap: true
                    scale: mouse.pressed ? 0.88 : Rules.hoverScale(slot.effect, slot.distance)
                    transform: Translate {
                        x: preview.position === "left" ? slot.lift : preview.position === "right" ? -slot.lift : 0
                        y: preview.position === "top" ? slot.lift : preview.position === "bottom" ? -slot.lift : 0
                    }
                    transformOrigin: !(slot.effect === "grow" || slot.effect === "grow-large" || slot.effect === "magnify") ? Item.Center
                        : preview.position === "top" ? Item.Top
                        : preview.position === "left" ? Item.Left
                        : preview.position === "right" ? Item.Right
                        : Item.Bottom
                    Behavior on scale { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
                }

                // An app whose icon can't be found shows its initial.
                Rectangle {
                    visible: icon.status !== Image.Ready
                    anchors.fill: icon
                    anchors.margins: Math.round(preview.iconSize * 0.06)
                    scale: icon.scale
                    transform: Translate {
                        x: preview.position === "left" ? slot.lift : preview.position === "right" ? -slot.lift : 0
                        y: preview.position === "top" ? slot.lift : preview.position === "bottom" ? -slot.lift : 0
                    }
                    radius: Math.round(width * 0.24)
                    color: Qt.tint(theme.accent, Qt.rgba(theme.background.r, theme.background.g, theme.background.b, 0.15 + (slot.index % 3) * 0.2))

                    Label {
                        anchors.centerIn: parent
                        text: String(slot.modelData.name || "?").charAt(0).toUpperCase()
                        color: theme.accentForeground
                        font.pixelSize: Math.round(preview.iconSize * 0.45)
                        font.weight: Font.DemiBold
                    }
                }

                // The line under an open app: short while open, long with focus.
                Rectangle {
                    readonly property int length: Rules.indicatorLength(preview.iconSize, slot.focused)
                    readonly property int thickness: Rules.indicatorThickness(preview.iconSize)
                    readonly property int across: Math.round((preview.inset - thickness) / 2)

                    visible: slot.open
                    width: preview.vertical ? thickness : length
                    height: preview.vertical ? length : thickness
                    radius: thickness / 2
                    color: slot.urgent ? preview.urgentColor
                        : slot.focused || !preview.settings.dimUnfocused ? preview.lineColor
                        : Qt.rgba(preview.fg.r, preview.fg.g, preview.fg.b, 0.55)
                    x: preview.position === "left" ? across
                        : preview.position === "right" ? preview.inset + preview.iconSize + across
                        : Math.round((preview.slotSize - width) / 2)
                    y: preview.position === "top" ? across
                        : preview.position === "bottom" ? preview.inset + preview.iconSize + across
                        : Math.round((preview.slotSize - height) / 2)

                    Behavior on width { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                    Behavior on height { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                    Behavior on color { ColorAnimation { duration: 150 } }
                }

                MouseArea {
                    id: mouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onContainsMouseChanged: containsMouse ? preview.hover(slot.index, slot) : preview.leave(slot.index)
                    onClicked: preview.activate(slot.index)
                }
            }
        }
    }

    // The preview card: a sample window for an open app, or the app's name.
    Rectangle {
        id: card
        objectName: "sampleCard"
        readonly property var app: preview.cardIndex >= 0 && preview.cardIndex < preview.samples.length ? preview.samples[preview.cardIndex] : null
        readonly property bool thumbnail: !!app && preview.settings.previews && preview.isOpen(preview.cardIndex)
        readonly property int thumbWidth: Math.round(Rules.previewWidth(preview.settings.previewSize, 1) * 0.55)
        readonly property point anchor: preview.cardSlot ? preview.cardSlot.mapToItem(preview, preview.cardSlot.width / 2, preview.cardSlot.height / 2) : Qt.point(0, 0)

        visible: !!app && !!preview.cardSlot
        width: thumbnail ? thumbWidth + 16 : nameLabel.implicitWidth + 20
        height: thumbnail ? thumbWidth * 0.625 + 44 : nameLabel.implicitHeight + 12
        radius: Math.min(8, theme.radius)
        color: theme.background
        border.width: 1
        border.color: Qt.rgba(preview.fg.r, preview.fg.g, preview.fg.b, 0.16)
        x: preview.vertical
            ? (preview.position === "left" ? dock.x + dock.width + 8 : dock.x - width - 8)
            : Math.max(6, Math.min(preview.width - width - 6, anchor.x - width / 2))
        y: !preview.vertical
            ? (preview.position === "top" ? dock.y + dock.height + 8 : dock.y - height - 8)
            : Math.max(6, Math.min(preview.height - height - 6, anchor.y - height / 2))

        Label {
            id: nameLabel
            visible: !card.thumbnail
            anchors.centerIn: parent
            text: card.app ? card.app.name : ""
            font.pixelSize: 12
        }

        Column {
            visible: card.thumbnail
            anchors.fill: parent
            anchors.margins: 8
            spacing: 6

            Label {
                width: parent.width
                text: card.app ? card.app.name : ""
                elide: Text.ElideRight
                font.pixelSize: 12
            }

            Rectangle {
                width: parent.width
                height: card.thumbWidth * 0.625
                radius: Math.min(4, theme.radius)
                color: Qt.tint(theme.background, Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.12))
                border.width: 1
                border.color: Qt.rgba(preview.fg.r, preview.fg.g, preview.fg.b, 0.1)

                Column {
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 5
                    Repeater {
                        model: [0.8, 0.55, 0.9, 0.4]
                        delegate: Rectangle {
                            required property var modelData
                            width: parent.width * modelData
                            height: 4
                            radius: 2
                            color: Qt.rgba(preview.fg.r, preview.fg.g, preview.fg.b, 0.18)
                        }
                    }
                }
            }
        }
    }
}
