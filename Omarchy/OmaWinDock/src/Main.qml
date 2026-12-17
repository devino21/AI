import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 980
    height: 780
    minimumWidth: 720
    minimumHeight: 520
    visible: true
    title: "OmaWinDock"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    readonly property color muted: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.62)
    readonly property var settings: backend.settings

    // Coming back to the window asks the shell again which dock it runs, so
    // a change made elsewhere shows without anything polling.
    onActiveChanged: if (active) backend.refresh()

    // Typing a color in a text field leaves the single-key shortcuts alone.
    readonly property bool typing: activeFocusItem instanceof TextInput

    Shortcut { sequence: "?"; enabled: !win.typing; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "F1"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Q"; enabled: !win.typing; onActivated: Qt.quit() }
    Shortcut { sequence: "Ctrl+Q"; onActivated: Qt.quit() }
    // C picks the line's color: brought into view, and switched to a color of
    // its own if it followed Windows blue or the theme.
    Shortcut {
        sequence: "C"
        enabled: !win.typing
        onActivated: {
            if (win.settings.indicatorColor !== "custom") backend.set("indicatorColor", "custom")
            Qt.callLater(function() {
                const y = lineColorButton.mapToItem(column, 0, 0).y
                page.contentY = Math.max(0, Math.min(page.contentHeight - page.height, y - page.height / 3))
                lineColorButton.openPicker()
            })
        }
    }
    Shortcut { sequence: "Ctrl+R"; onActivated: backend.refresh() }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        Flickable {
            id: page
            anchors.fill: parent
            contentWidth: width
            contentHeight: column.implicitHeight + 48
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            ColumnLayout {
                id: column
                width: Math.min(page.width - 48, 900)
                x: Math.round((page.width - width) / 2)
                y: 24
                spacing: 6

                // The app, and whether it is the dock the desktop runs.
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 16

                    Image {
                        Layout.preferredWidth: 52
                        Layout.preferredHeight: 52
                        source: "qrc:/omawindock.svg"
                        sourceSize: Qt.size(104, 104)
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Label {
                            text: "OmaWinDock"
                            font.pixelSize: 26
                            font.weight: Font.DemiBold
                        }

                        Label {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignLeft
                            text: qsTr("Omarchy's dock with the Windows 11 taskbar's touches")
                            color: win.muted
                            font.pixelSize: 13
                            elide: Text.ElideRight
                        }
                    }

                    BusyIndicator {
                        visible: backend.busy
                        running: backend.busy
                        Layout.preferredWidth: 32
                        Layout.preferredHeight: 32
                        Material.accent: theme.accent
                    }

                    ColumnLayout {
                        spacing: 0

                        Label {
                            Layout.alignment: Qt.AlignRight
                            objectName: "state"
                            text: backend.busy ? backend.progress
                                : backend.enabled ? qsTr("On") : qsTr("Off")
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                        }

                        Label {
                            Layout.alignment: Qt.AlignRight
                            text: backend.enabled ? qsTr("OmaWinDock is your dock") : qsTr("Omarchy's dock is in use")
                            color: win.muted
                            font.pixelSize: 12
                        }
                    }

                    SettingSwitch {
                        objectName: "useDock"
                        enabled: !backend.busy
                        value: backend.enabled
                        onFlipped: function(on) { on ? backend.turnOn() : backend.turnOff() }
                    }
                }

                // Something went wrong: what, in the words of whatever said so.
                Banner {
                    objectName: "errorBanner"
                    visible: backend.error.length > 0
                    tint: theme.colors.red || "#E81123"
                    text: backend.error
                    actionText: qsTr("Dismiss")
                    onAction: backend.dismissError()
                }

                Banner {
                    visible: backend.restartNeeded && !backend.busy
                    tint: theme.accent
                    text: qsTr("The Omarchy shell is still running an older dock. Restart it to load this one.")
                    actionText: qsTr("Restart shell")
                    onAction: backend.restartShell()
                }

                Banner {
                    visible: !backend.enabled && !backend.busy
                    tint: theme.colors.yellow || theme.accent
                    text: qsTr("Omarchy's own dock is in use. Turn OmaWinDock on to use these settings.")
                    actionText: qsTr("Turn on")
                    onAction: backend.turnOn()
                }

                DockPreview {
                    Layout.fillWidth: true
                    Layout.topMargin: 12
                    Layout.preferredHeight: backend.position === "left" || backend.position === "right" ? 260 : 200
                }

                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignLeft
                    text: qsTr("A sample of your dock. Point at an app to see its preview; click one to give it focus, and click it again to minimize it.")
                    color: win.muted
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                }

                SettingSection {
                    title: qsTr("Dock behaviors")

                    SettingRow {
                        title: qsTr("Position")
                        description: qsTr("The screen edge the dock sits on. The bar's edge isn't offered.")
                        SettingCombo {
                            objectName: "position"
                            value: backend.position
                            options: [
                                { value: "bottom", text: qsTr("Bottom") },
                                { value: "top", text: qsTr("Top") },
                                { value: "left", text: qsTr("Left") },
                                { value: "right", text: qsTr("Right") }
                            ].filter(function(option) { return option.value !== backend.barEdge || option.value === backend.position })
                            onChosen: function(value) { backend.setDock("position", value) }
                        }
                    }

                    SettingRow {
                        title: qsTr("Alignment")
                        description: qsTr("Center the apps, or line them up from the start of the edge as Windows 11 can.")
                        SettingCombo {
                            objectName: "alignment"
                            value: win.settings.alignment
                            options: [
                                { value: "center", text: qsTr("Center") },
                                { value: "start", text: qsTr("Start") }
                            ]
                            onChosen: function(value) { backend.set("alignment", value) }
                        }
                    }

                    SettingRow {
                        title: qsTr("Automatically hide the dock")
                        description: qsTr("A hidden dock comes back when the pointer reaches its edge.")
                        SettingCombo {
                            objectName: "visibility"
                            value: backend.visibility
                            options: [
                                { value: "always", text: qsTr("Never: always show it") },
                                { value: "first-app", text: qsTr("When a window is open") },
                                { value: "hidden", text: qsTr("Always: show it at the edge") },
                                { value: "off", text: qsTr("Turn the dock off") }
                            ]
                            onChosen: function(value) { backend.setDock("visibility", value) }
                        }
                    }

                    SettingRow {
                        title: qsTr("Icon size")
                        description: qsTr("How big the app icons are, before the desktop's text size scales them.")

                        RowLayout {
                            spacing: 12

                            Repeater {
                                model: [
                                    { name: "small", text: qsTr("Small") },
                                    { name: "medium", text: qsTr("Medium") },
                                    { name: "large", text: qsTr("Large") }
                                ]
                                delegate: Button {
                                    required property var modelData
                                    readonly property int size: backend.iconSizePreset(modelData.name)
                                    text: modelData.text
                                    flat: win.settings.iconSize !== size
                                    highlighted: win.settings.iconSize === size
                                    Material.roundedScale: theme.radius
                                    Material.accent: theme.accent
                                    focusPolicy: Qt.StrongFocus
                                    onClicked: backend.set("iconSize", size)
                                }
                            }

                            SettingSlider {
                                objectName: "iconSize"
                                from: backend.iconSizeMin
                                to: backend.iconSizeMax
                                value: win.settings.iconSize
                                valueText: qsTr("%1 px").arg(Math.round(value))
                                onMoved: function(value) { backend.set("iconSize", Math.round(value)) }
                            }
                        }
                    }

                    SettingRow {
                        title: qsTr("Background")
                        description: qsTr("The shelf the icons stand on: frosted glass that blurs what is behind it, solid, tinted with the line's color, or nothing at all.")
                        SettingCombo {
                            objectName: "background"
                            value: backend.background === "none" ? "none" : win.settings.shelfStyle
                            options: [
                                { value: "glass", text: qsTr("Glassy") },
                                { value: "solid", text: qsTr("Solid") },
                                { value: "tinted", text: qsTr("Tinted with the line color") },
                                { value: "none", text: qsTr("Invisible: icons only") }
                            ]
                            onChosen: function(value) {
                                if (value === "none") {
                                    backend.setDock("background", "none")
                                    return
                                }
                                backend.set("shelfStyle", value)
                                if (backend.background === "none") backend.setDock("background", "auto")
                            }
                        }
                    }

                    SettingRow {
                        title: qsTr("Show the background")
                        description: qsTr("Keep the dock clear on an empty desktop, as Omarchy does, or always stand it on its background.")
                        available: backend.background !== "none"
                        SettingCombo {
                            objectName: "backgroundWhen"
                            value: backend.background === "glassy" ? "glassy" : "auto"
                            options: [
                                { value: "auto", text: qsTr("Once a window is open") },
                                { value: "glassy", text: qsTr("Always") }
                            ]
                            onChosen: function(value) { backend.setDock("background", value) }
                        }
                    }

                    SettingRow {
                        title: qsTr("Background opacity")
                        description: qsTr("How much of the background shows through a glassy or tinted shelf.")
                        available: backend.background !== "none" && win.settings.shelfStyle !== "solid"
                        SettingSlider {
                            objectName: "shelfOpacity"
                            from: 30
                            to: 100
                            stepSize: 5
                            value: win.settings.shelfOpacity
                            valueText: qsTr("%1%").arg(Math.round(value))
                            onMoved: function(value) { backend.set("shelfOpacity", Math.round(value)) }
                        }
                    }

                    SettingRow {
                        title: qsTr("Show the apps button")
                        description: qsTr("The grid at the start of the dock that opens every app. Super + Alt + Space opens it too.")
                        SettingSwitch {
                            objectName: "showAppsButton"
                            value: win.settings.showAppsButton
                            onFlipped: function(on) { backend.set("showAppsButton", on) }
                        }
                    }
                }

                SettingSection {
                    title: qsTr("Open apps")

                    SettingRow {
                        title: qsTr("Line under open apps")
                        description: qsTr("Its color. The line stretches under the app that has focus.")

                        RowLayout {
                            spacing: 10

                            ColorButton {
                                id: lineColorButton
                                objectName: "customColor"
                                visible: win.settings.indicatorColor === "custom"
                                title: qsTr("Line color")
                                value: win.settings.customColor
                                onPicked: function(value) { backend.set("customColor", value) }
                            }

                            SettingCombo {
                                objectName: "indicatorColor"
                                implicitWidth: 180
                                value: win.settings.indicatorColor
                                options: [
                                    { value: "blue", text: qsTr("Windows blue") },
                                    { value: "accent", text: qsTr("Theme accent") },
                                    { value: "custom", text: qsTr("Custom") }
                                ]
                                onChosen: function(value) { backend.set("indicatorColor", value) }
                            }
                        }
                    }

                    SettingRow {
                        title: qsTr("Dim the line for apps not in focus")
                        description: qsTr("Windows 11 draws a gray dash under open apps and keeps the color for the one in focus.")
                        SettingSwitch {
                            objectName: "dimUnfocused"
                            value: win.settings.dimUnfocused
                            onFlipped: function(on) { backend.set("dimUnfocused", on) }
                        }
                    }

                    SettingRow {
                        title: qsTr("Pointing at an app")
                        description: qsTr("Light a tile behind it as Windows 11 does, grow the icon, magnify it and its neighbours as macOS does, or lift it.")
                        SettingCombo {
                            objectName: "hoverEffect"
                            value: win.settings.hoverEffect
                            options: [
                                { value: "highlight", text: qsTr("Highlight") },
                                { value: "grow", text: qsTr("Grow") },
                                { value: "grow-large", text: qsTr("Grow larger") },
                                { value: "magnify", text: qsTr("Magnify") },
                                { value: "lift", text: qsTr("Lift") },
                                { value: "none", text: qsTr("None") }
                            ]
                            onChosen: function(value) { backend.set("hoverEffect", value) }
                        }
                    }

                    SettingRow {
                        title: qsTr("Click the app in focus to minimize it")
                        description: qsTr("A second click on an app's only window minimizes it to the dock. Shift or middle click opens a new window.")
                        SettingSwitch {
                            objectName: "clickToMinimize"
                            value: win.settings.clickToMinimize
                            onFlipped: function(on) { backend.set("clickToMinimize", on) }
                        }
                    }

                    SettingRow {
                        title: qsTr("Flash apps that need attention")
                        description: qsTr("An app asking for you flashes until you switch to it, and brings a hidden dock out for a moment.")
                        RowLayout {
                            spacing: 10

                            ColorButton {
                                objectName: "urgentColor"
                                enabled: win.settings.flashUrgent
                                opacity: enabled ? 1 : 0.45
                                title: qsTr("Flash color")
                                value: win.settings.urgentColor
                                themeColor: theme.colors.red || "#E81123"
                                themeLabel: qsTr("Theme color")
                                onPicked: function(value) { backend.set("urgentColor", value) }
                            }

                            SettingSwitch {
                                objectName: "flashUrgent"
                                value: win.settings.flashUrgent
                                onFlipped: function(on) { backend.set("flashUrgent", on) }
                            }
                        }
                    }
                }

                SettingSection {
                    title: qsTr("Window previews")

                    SettingRow {
                        title: qsTr("Show window previews")
                        description: qsTr("Pointing at an open app shows a live thumbnail of each of its windows. Click one to switch to it; middle click closes it.")
                        SettingSwitch {
                            objectName: "previews"
                            value: win.settings.previews
                            onFlipped: function(on) { backend.set("previews", on) }
                        }
                    }

                    SettingRow {
                        title: qsTr("Preview size")
                        available: win.settings.previews
                        SettingCombo {
                            objectName: "previewSize"
                            value: win.settings.previewSize
                            options: [
                                { value: "small", text: qsTr("Small") },
                                { value: "medium", text: qsTr("Medium") },
                                { value: "large", text: qsTr("Large") }
                            ]
                            onChosen: function(value) { backend.set("previewSize", value) }
                        }
                    }

                    SettingRow {
                        title: qsTr("Delay before showing")
                        description: qsTr("How long the pointer rests on an app before its previews or name show.")
                        SettingSlider {
                            objectName: "previewDelay"
                            from: 0
                            to: 1500
                            stepSize: 50
                            value: win.settings.previewDelay
                            valueText: qsTr("%1 ms").arg(Math.round(value))
                            onMoved: function(value) { backend.set("previewDelay", Math.round(value)) }
                        }
                    }
                }

                SettingSection {
                    title: qsTr("Displays")

                    SettingRow {
                        title: qsTr("Show the dock on")
                        description: qsTr("Every display, only the one with focus, or one display of your choosing.")
                        SettingCombo {
                            objectName: "displays"
                            value: win.settings.displays
                            options: {
                                var list = [
                                    { value: "all", text: qsTr("All displays") },
                                    { value: "focused", text: qsTr("The display in focus") }
                                ]
                                var names = backend.monitors.slice()
                                var chosen = win.settings.displays
                                if (chosen !== "all" && chosen !== "focused" && names.indexOf(chosen) < 0) names.push(chosen)
                                for (let i = 0; i < names.length; i++) list.push({ value: names[i], text: qsTr("Only %1").arg(names[i]) })
                                return list
                            }
                            onChosen: function(value) { backend.set("displays", value) }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: 22
                    spacing: 12

                    Button {
                        objectName: "reset"
                        text: qsTr("Reset to defaults")
                        flat: true
                        Material.roundedScale: theme.radius
                        focusPolicy: Qt.StrongFocus
                        onClicked: confirmReset.open()
                    }

                    Item { Layout.fillWidth: true }

                    Label {
                        text: qsTr("Press ? for shortcuts · version %1").arg(backend.version)
                        color: win.muted
                        font.pixelSize: 12
                    }
                }
            }
        }
    }

    component Banner: Rectangle {
        id: banner

        property color tint
        property string text
        property string actionText
        signal action()

        Layout.fillWidth: true
        Layout.topMargin: 8
        implicitHeight: bannerRow.implicitHeight + 20
        radius: Math.min(8, theme.radius)
        color: Qt.tint(theme.background, Qt.rgba(tint.r, tint.g, tint.b, 0.16))
        border.width: 1
        border.color: Qt.rgba(tint.r, tint.g, tint.b, 0.45)

        RowLayout {
            id: bannerRow
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 10
            spacing: 12

            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignLeft
                text: banner.text
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
            }

            Button {
                text: banner.actionText
                flat: true
                Material.roundedScale: theme.radius
                focusPolicy: Qt.StrongFocus
                onClicked: banner.action()
            }
        }
    }

    Dialog {
        id: confirmReset
        objectName: "confirmReset"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        title: qsTr("Reset OmaWinDock's settings?")
        standardButtons: Dialog.Reset | Dialog.Cancel
        Material.roundedScale: theme.radius
        onReset: {
            backend.resetDefaults()
            close()
        }

        Label {
            LayoutMirroring.enabled: win.rightToLeft
            width: 380
            text: qsTr("Alignment, icon size, the line, previews and the rest go back to how they started. Position, visibility, background and your pinned apps are Omarchy's dock settings and stay as they are.")
            wrapMode: Text.WordWrap
        }
    }

    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 24
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection || theme.accent
            radius: theme.radius
        }

        ColumnLayout {
            spacing: 8
            // A popup is not an Item and doesn't inherit the window's
            // mirroring, so its content opts in.
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                text: qsTr("Shortcuts")
                font.pixelSize: 16
                font.weight: Font.DemiBold
                Layout.bottomMargin: 6
            }

            Repeater {
                model: [
                    { keys: "Tab", action: qsTr("Move between settings") },
                    { keys: "Space", action: qsTr("Flip a switch or open a list") },
                    { keys: "C", action: qsTr("Pick the line color") },
                    { keys: "Ctrl+R", action: qsTr("Check which dock is running") },
                    { keys: "? / F1", action: qsTr("Show or hide the shortcuts") },
                    { keys: "Q / Ctrl+Q", action: qsTr("Quit") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    spacing: 24

                    Label {
                        Layout.preferredWidth: 96
                        text: modelData.keys
                        color: theme.accent
                        font.bold: true
                    }
                    Label { text: modelData.action }
                }
            }
        }
    }
}
