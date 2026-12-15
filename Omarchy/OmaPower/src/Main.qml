import QtQuick
import QtCore
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "ui.js" as Ui

ApplicationWindow {
    id: win
    width: 980
    height: 680
    minimumWidth: 760
    minimumHeight: 520
    visible: true
    title: "OmaPower"
    color: Ui.base(theme)
    font.pixelSize: 13
    font.family: "Adwaita Sans"

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: Ui.accent(theme)
    Material.background: Ui.card(theme)
    Material.foreground: Ui.ink(theme)

    readonly property bool rightToLeft: Qt.locale(translator.language).textDirection === Qt.RightToLeft
    // Plans, Plan settings, System and Awake.
    property int page: 0
    property string editPlanId: backend.activePlan
    // Suppress page changes and plan actions while a dialog has the keyboard.
    readonly property bool typing: nameDialog.visible || autoDialog.visible || manual.visible
        || deleteDialog.visible || device.visible || unsavedDialog.visible
    property bool closeAfterSave: false
    Choices { id: choiceSet }

    function showPlan(planId) {
        win.editPlanId = planId
        win.page = 1
    }

    function requestQuit() {
        if (backend.dirty) unsavedDialog.open()
        else Qt.quit()
    }

    onPageChanged: {
        if (page === 3 || page === 0) backend.refreshIdle()
        pageIn.restart()
    }

    onClosing: function(close) {
        if (backend.dirty) {
            close.accepted = false
            unsavedDialog.open()
        }
    }

    // Coming back to the window: the shell may have restarted, the charger
    // come out, or the command line changed something meanwhile.
    onActiveChanged: if (active) backend.refresh()

    Connections {
        target: backend
        function onApplied(ok) {
            if (win.closeAfterSave && ok) Qt.quit()
            win.closeAfterSave = false
        }
    }

    Shortcut { sequence: "?"; enabled: !win.typing; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "F1"; enabled: !win.typing; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Q"; enabled: !win.typing; onActivated: win.requestQuit() }
    Shortcut { sequence: "Ctrl+Q"; enabled: !win.typing; onActivated: win.requestQuit() }
    Shortcut { sequence: "Ctrl+S"; enabled: !win.typing && backend.dirty && !backend.busy; onActivated: backend.save() }
    Shortcut { sequence: "1"; enabled: !win.typing; onActivated: win.page = 0 }
    Shortcut { sequence: "2"; enabled: !win.typing; onActivated: win.page = 1 }
    Shortcut { sequence: "3"; enabled: !win.typing; onActivated: win.page = 2 }
    Shortcut { sequence: "N"; enabled: !win.typing; onActivated: nameDialog.openCreate() }

    Settings {
        id: appearance
        location: StandardPaths.writableLocation(StandardPaths.AppConfigLocation) + "/appearance.ini"
        property bool artwork: true
    }
    Shortcut { sequence: "4"; enabled: !win.typing; onActivated: win.page = 3 }
    Shortcut { sequence: "A"; enabled: !win.typing; onActivated: autoDialog.open() }
    Shortcut { sequence: "D"; enabled: !win.typing; onActivated: device.open() }

    ColumnLayout {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true
        spacing: 0
        AppHeader {
            Layout.fillWidth: true
            current: win.page
            onSelected: function(i) { win.page = i }
        }
        Callout {
            objectName: "errors"
            visible: backend.errors.length > 0 || backend.loadError !== ""
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            Layout.topMargin: 10
            icon: "alert"
            tint: Ui.danger(theme)
            text: backend.errors.length ? backend.errors.join("\n") : backend.loadError
            Pill {
                visible: backend.errors.length > 0
                kind: "ghost"
                text: qsTr("Dismiss")
                onClicked: backend.clearErrors()
            }
        }
        StackLayout {
            id: stack
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: win.width < 900 ? 16 : 24
            Layout.rightMargin: Layout.leftMargin
            currentIndex: win.page
            PlansPage {
                choices: choiceSet
                artwork: appearance.artwork
                onEditRequested: function(id) { win.showPlan(id) }
                onCreateRequested: nameDialog.openCreate()
                onAutoRequested: autoDialog.open()
                onAwakeRequested: win.page = 3
                onUseRequested: function(id, isNew) {
                    if (isNew || backend.saved.autoSwitch.enabled || backend.draft.autoSwitch.enabled) {
                        manual.targetId = id
                        manual.isNew = isNew
                        manual.open()
                    } else backend.activatePlan(id)
                }
            }
            PlanSettingsPage {
                choices: choiceSet
                planId: win.editPlanId
                onPlanPicked: function(id) { win.editPlanId = id }
                onRenameRequested: function(id) { nameDialog.openRename(id) }
                onDeleteRequested: function(id) { deleteDialog.openFor(id) }
            }
            SystemPage {
                choices: choiceSet
                artwork: appearance.artwork
                onArtworkChosen: function(v) { appearance.artwork = v }
                onDetailsRequested: device.open()
                onAutoRequested: autoDialog.open()
            }
            AwakePage { onSettingsRequested: win.page = 2 }
        }
        AppFooter {
            Layout.fillWidth: true
            page: win.page
            onServiceRequested: win.page = 2
            onShortcutsRequested: help.open()
        }
    }
    NumberAnimation {
        id: pageIn
        target: stack
        property: "opacity"
        from: 0.72
        to: 1
        duration: 145
    }

    Modal {
        id: autoDialog
        objectName: "automatic"
        anchors.centerIn: Overlay.overlay
        modal: true
        padding: 20
        title: qsTr("Automatic plan switching")
        background: RoundedBackground {}
        property bool active
        property string ac
        property string battery
        onAboutToShow: {
            const rules = backend.draft.autoSwitch
            active = rules.enabled
            ac = rules.ac
            battery = rules.battery
        }
        width: 482
        contentItem: ColumnLayout {
            spacing: 16
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true
            RowLayout {
                Label { Layout.fillWidth: true; text: qsTr("Switch plans when power changes"); font.weight: Font.DemiBold }
                Toggle {
                    objectName: "autoEnabled"
                    hint: qsTr("Automatic plan switching")
                    on: autoDialog.active
                    onChosen: function(v) { autoDialog.active = v }
                }
            }
            Repeater {
                model: ["ac", "battery"]
                delegate: RowLayout {
                    required property string modelData
                    Layout.fillWidth: true
                    Icon {
                        name: modelData === "ac" ? "plug" : "battery"
                        color: Ui.accent(theme)
                    }
                    Label { Layout.fillWidth: true; text: choiceSet.sourceName(modelData) }
                    SettingCombo {
                        objectName: "auto-" + modelData
                        Accessible.name: choiceSet.sourceName(modelData)
                        Layout.preferredWidth: 248
                        choices: choiceSet.planOptions(backend.plans)
                        value: modelData === "ac" ? autoDialog.ac : autoDialog.battery
                        onChosen: function(v) {
                            if (modelData === "ac") autoDialog.ac = v
                            else autoDialog.battery = v
                        }
                    }
                }
            }
            Label {
                Layout.fillWidth: true
                text: qsTr("Select Done, then Save changes. Each plan’s timers and power mode work even with OmaPower closed. Choosing a plan manually turns off automatic switching.")
                wrapMode: Text.Wrap
                color: Ui.dim(theme)
            }
            Label {
                Layout.fillWidth: true
                visible: !backend.serviceEnabled
                text: qsTr("Enable the idle service in System to switch idle timers.")
                color: Ui.hint(theme)
                wrapMode: Text.Wrap
            }
            Label {
                Layout.fillWidth: true
                visible: !backend.hasBattery
                text: qsTr("No battery detected. This machine uses the plugged-in plan.")
                color: Ui.hint(theme)
                wrapMode: Text.Wrap
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                Pill { text: qsTr("Cancel"); kind: "ghost"; onClicked: autoDialog.close() }
                Pill {
                    objectName: "applyAuto"
                    text: qsTr("Done")
                    kind: "filled"
                    enabled: !backend.busy
                    onClicked: {
                        backend.setAutoSwitch(autoDialog.active, autoDialog.ac, autoDialog.battery)
                        autoDialog.close()
                    }
                }
            }
        }
    }

    Modal {
        id: manual
        objectName: "manualPlan"
        property string targetId
        property bool isNew
        anchors.centerIn: Overlay.overlay
        modal: true
        padding: 18
        title: qsTr("Use this plan now?")
        background: RoundedBackground {}
        width: 422
        contentItem: ColumnLayout {
            spacing: 16
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true
            Label {
                Layout.fillWidth: true
                text: [manual.isNew ? qsTr("Using a new plan saves all pending changes.") : "",
                       backend.saved.autoSwitch.enabled || backend.draft.autoSwitch.enabled
                           ? qsTr("Choosing a plan manually turns off automatic switching.") : ""].filter(Boolean).join("\n")
                wrapMode: Text.Wrap
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                Pill { text: qsTr("Cancel"); kind: "ghost"; onClicked: manual.close() }
                Pill {
                    objectName: "useManual"
                    text: manual.isNew ? qsTr("Save & use") : qsTr("Use plan")
                    kind: "filled"
                    onClicked: {
                        backend.activatePlan(manual.targetId)
                        manual.close()
                    }
                }
            }
        }
    }

    Modal {
        id: device
        objectName: "deviceDetailsDialog"
        anchors.centerIn: Overlay.overlay
        modal: true
        padding: 20
        title: qsTr("Device details")
        background: RoundedBackground {}
        width: 489
        contentItem: ColumnLayout {
            spacing: 14
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true
            Repeater {
                model: [
                    [qsTr("Name"), backend.hostname],
                    [qsTr("Kind"), backend.laptop ? qsTr("Laptop") : qsTr("Desktop")],
                    [qsTr("Power"), choiceSet.sourceName(backend.onBattery ? "battery" : "ac")],
                    [qsTr("Hibernate"), backend.canHibernate ? qsTr("Set up") : qsTr("Not set up")],
                    [qsTr("Power modes"), backend.powerModes.length ? backend.powerModes.map(function(v) {
                        return choiceSet.powerModeText(v)
                    }).join(", ") : qsTr("Not available")],
                    [qsTr("Plans file"), "~/.config/omapower/config.json"],
                    [qsTr("Version"), Qt.application.version]
                ]
                delegate: RowLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    Label { text: modelData[0]; color: Ui.dim(theme); Layout.preferredWidth: 105 }
                    Label {
                        Layout.fillWidth: true
                        text: modelData[1]
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        horizontalAlignment: Text.AlignRight
                    }
                }
            }
            Pill { text: qsTr("Done"); kind: "filled"; Layout.alignment: Qt.AlignRight; onClicked: device.close() }
        }
    }

    // The dialogs share one rounded look.
    component Modal: Dialog {
        Overlay.modal: Rectangle { color: Ui.alpha("#01041a", theme.light ? 0.35 : 0.68) }
    }

    component RoundedBackground: Rectangle {
        color: Ui.card(theme)
        border.color: Ui.line(theme)
        radius: 18
    }

    // Name a new plan (and pick the one it starts from), or rename one.
    Modal {
        id: nameDialog
        objectName: "nameDialog"
        property string renaming: ""
        property string basedOn: "balanced"
        readonly property string name: nameField.text.trim()
        readonly property bool taken: name.length > 0 && backend.planNameTaken(name, renaming)

        function openCreate() {
            renaming = ""
            basedOn = backend.plans.some(function(p) { return p.id === backend.activePlan }) ? backend.activePlan : "balanced"
            nameField.text = ""
            open()
        }
        function openRename(planId) {
            renaming = planId
            const list = backend.plans
            for (let i = 0; i < list.length; i++) {
                if (list[i].id === planId) nameField.text = list[i].name
            }
            open()
        }
        function accept() {
            if (name.length === 0 || taken) return
            if (renaming) {
                backend.renamePlan(renaming, name)
            } else {
                const id = backend.createPlan(name, basedOn)
                if (id) win.showPlan(id)
            }
            close()
        }

        anchors.centerIn: Overlay.overlay
        modal: true
        padding: 18
        title: renaming ? qsTr("Rename plan") : qsTr("Create a power plan")
        onOpened: nameField.forceActiveFocus()
        background: RoundedBackground {}

        width: 402
        contentItem: ColumnLayout {
            spacing: 12
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            TextField {
                id: nameField
                objectName: "nameField"
                Layout.fillWidth: true
                placeholderText: qsTr("Plan name")
                maximumLength: 64
                Material.roundedScale: Material.MediumScale
                onAccepted: nameDialog.accept()
            }
            Label {
                visible: nameDialog.taken
                text: qsTr("There is already a plan with that name.")
                font.pixelSize: 12
                color: Ui.color(theme, "red", Ui.ink(theme))
            }
            RowLayout {
                visible: !nameDialog.renaming
                spacing: 10
                Label {
                    Layout.fillWidth: true
                    text: qsTr("Start from")
                }
                SettingCombo {
                    Layout.preferredWidth: 200
                    choices: {
                        const out = []
                        const list = backend.plans
                        for (let i = 0; i < list.length; i++)
                            out.push({ value: list[i].id, text: choiceSet.planName(list[i]) })
                        return out
                    }
                    value: nameDialog.basedOn
                    onChosen: function(value) { nameDialog.basedOn = value }
                }
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                spacing: 6
                Pill {
                    kind: "ghost"
                    text: qsTr("Cancel")
                    size: 12
                    onClicked: nameDialog.close()
                }
                Pill {
                    kind: "filled"
                    glyph: nameDialog.renaming ? "pencil" : "plus"
                    text: nameDialog.renaming ? qsTr("Rename") : qsTr("Create")
                    enabled: nameDialog.name.length > 0 && !nameDialog.taken
                    size: 12
                    onClicked: nameDialog.accept()
                }
            }
        }
    }

    Modal {
        id: deleteDialog
        property string planId: ""
        function openFor(id) {
            planId = id
            open()
        }
        anchors.centerIn: Overlay.overlay
        modal: true
        padding: 18
        title: qsTr("Delete this plan?")
        background: RoundedBackground {}
        width: 382
        contentItem: ColumnLayout {
            spacing: 12
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: qsTr("Saving removes this plan. Manual selection falls back to Balanced. Automatic assignments using it return to their built-in defaults.")
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                spacing: 6
                Pill {
                    kind: "ghost"
                    text: qsTr("Keep it")
                    size: 12
                    onClicked: deleteDialog.close()
                }
                Pill {
                    kind: "soft"
                    tint: Ui.color(theme, "red", Ui.accent(theme))
                    glyph: "trash"
                    text: qsTr("Delete")
                    size: 12
                    onClicked: {
                        backend.deletePlan(deleteDialog.planId)
                        win.editPlanId = backend.activePlan
                        deleteDialog.close()
                    }
                }
            }
        }
    }

    // Leaving with changes that aren't saved. Escape keeps the window open.
    Modal {
        id: unsavedDialog
        objectName: "unsavedDialog"
        anchors.centerIn: Overlay.overlay
        modal: true
        padding: 18
        title: qsTr("Save your changes?")
        background: RoundedBackground {}
        width: 402
        contentItem: ColumnLayout {
            spacing: 12
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: qsTr("You changed settings that aren't saved yet.")
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                spacing: 6
                Pill {
                    kind: "ghost"
                    text: qsTr("Cancel")
                    size: 12
                    onClicked: unsavedDialog.close()
                }
                Pill {
                    kind: "ghost"
                    text: qsTr("Don't save")
                    size: 12
                    onClicked: {
                        backend.revert()
                        Qt.quit()
                    }
                }
                Pill {
                    kind: "filled"
                    glyph: "save"
                    text: qsTr("Save")
                    size: 12
                    onClicked: {
                        win.closeAfterSave = true
                        unsavedDialog.close()
                        backend.save()
                    }
                }
            }
        }
    }

    Popup {
        id: help
        Overlay.modal: Rectangle { color: Ui.alpha("#01041a", theme.light ? 0.35 : 0.68) }
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 20
        background: RoundedBackground {}

        ColumnLayout {
            spacing: 8
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                text: qsTr("Shortcuts")
                font.pixelSize: 15
                font.bold: true
                Layout.bottomMargin: 4
            }
            Repeater {
                model: [
                    { keys: "1 – 4", action: qsTr("Go to a page") },
                    { keys: "A", action: qsTr("Automatic plan switching") },
                    { keys: "D", action: qsTr("Device details") },
                    { keys: "N", action: qsTr("Create a power plan") },
                    { keys: "Ctrl+S", action: qsTr("Save changes") },
                    { keys: "Tab", action: qsTr("Move between settings") },
                    { keys: "Space", action: qsTr("Open a drop-down") },
                    { keys: "? / F1", action: qsTr("Show or hide the shortcuts") },
                    { keys: "Q", action: qsTr("Quit") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    spacing: 14

                    Rectangle {
                        Layout.preferredWidth: 76
                        implicitHeight: 24
                        radius: 8
                        color: Ui.alpha(Ui.accent(theme), 0.15)
                        Label {
                            anchors.centerIn: parent
                            text: modelData.keys
                            color: Ui.accent(theme)
                            font.bold: true
                            font.pixelSize: 12
                        }
                    }
                    Label { text: modelData.action }
                }
            }
        }
    }
}
