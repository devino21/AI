pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1060
    height: 770
    minimumWidth: 550
    minimumHeight: 440
    visible: true
    title: "OmaCertInstall"
    color: theme.background
    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground
    font.family: "Adwaita Sans"
    font.pixelSize: unit + 3
    readonly property int unit: theme.textSize
    readonly property bool rtl: Qt.locale(translator.language).textDirection === Qt.RightToLeft
    readonly property color fg: theme.foreground
    readonly property color bg: theme.background
    readonly property color accent: theme.accent
    readonly property color line: blend(bg, fg, .16)
    readonly property color muted: blend(bg, fg, theme.light ? .82 : .72)
    readonly property color panel: blend(bg, fg, .047)
    readonly property color sunken: blend(bg, theme.light ? "white" : "black", theme.light ? .67 : .18)
    readonly property color bad: blend(theme.colors.red, fg, theme.light ? .32 : .26)
    readonly property color good: blend(theme.colors.green, fg, theme.light ? .33 : .06)
    readonly property color caution: blend(theme.colors.yellow, fg, theme.light ? .45 : .08)
    readonly property bool narrow: width < 900 + (unit-12)*25
    readonly property int margin: narrow ? 22 : 36
    readonly property var cert: backend.details
    readonly property bool loaded: !!cert.sha256
    readonly property bool shared: loaded && cert.sharedOnly
    readonly property bool busy: backend.operation !== ""
    readonly property bool fetching: backend.operation === "fetch"
    readonly property bool modalOpen: guide.visible || downloads.visible || help.visible || confirm.visible || deletion.visible || prewarmSheet.visible || reminders.visible
    property bool managed: backend.startDashboard
    property int filter: 0
    property var chosen: []
    property var pending: ({})
    property var pauseTarget: ({})
    readonly property var warm: managed
        ? backend.targets.find(t => t.prewarmed && backend.records.some(r => r.target === t.id && matches(r, filter)))
        : selected.find(t => t.prewarmed)
    readonly property var targets: backend.targets.filter(t => t.shared === shared || (!t.database && !!t.reason))
    readonly property var available: targets.filter(t => t.ready && !saved(t.id))
    readonly property var selected: available.filter(t => chosen.includes(t.id))
    readonly property bool needsClose: selected.some(t => t.running)
    property bool restartBrowsers: false
    readonly property bool unknownOwner: selected.some(t => t.running && t.lockPid <= 1)
    readonly property bool restarting: restartBrowsers && needsClose && !shared && !unknownOwner
    readonly property string restartNames: selected.filter(t => t.running).map(t => t.name)
        .filter((name, i, names) => names.indexOf(name) === i).join(", ")
    readonly property string selectionKey: JSON.stringify(selected.map(t => [t.id, t.database, t.lockPid, t.running, t.prewarmed]))
    readonly property bool canReview: loaded && !cert.problem && selected.length > 0 && !busy

    function blend(a: color, b: color, t: real): color {
        return Qt.rgba(a.r+(b.r-a.r)*t, a.g+(b.g-a.g)*t, a.b+(b.b-a.b)*t,1)
    }
    function matches(r, group) {
        if (group === 1) return r.store === "present"
        if (group === 2) return r.days > 0 && r.days <= 30
        if (group === 3) return r.attention
        return true
    }
    function history(id) {
        return loaded ? backend.records.find(r => r.sha256 === cert.sha256 && r.target === id) : undefined
    }
    function saved(id) {
        const r = history(id)
        return !!r && r.store !== "missing"
    }
    function formatDate(d) {
        const lang = translator.language
        return d ? d.toLocaleDateString(Qt.locale(), "d MMM yyyy") : "—"
    }
    function fp(hash) {
        if (!hash) return ""
        const groups = hash.toUpperCase().match(/.{1,4}/g)
        return groups.slice(0,8).join(" ") + "\n" + groups.slice(8).join(" ")
    }
    function switchPage(value) {
        filter = 0
        managed = value
        scroller.contentY = 0
        if (!busy) backend.refresh()
    }
    function focusSource() {
        managed = false
        scroller.contentY = 0
        source.forceActiveFocus()
        source.selectAll()
    }
    function fetchNow() {
        if (!busy && source.text.trim()) {
            backend.fetch(source.text)
            scroller.contentY = 0
        }
    }
    function recheck(r) {
        source.text = r.origin
        managed = false
        chosen = []
        scroller.contentY = 0
        backend.fetch(r.origin, r.sha256)
    }
    function openReview() {
        if (!canReview) return
        confirm.reviewed = selectionKey
        verified.checked = false
        confirm.open()
    }
    function refreshProfiles() {
        refreshButton.requested = true
        backend.refresh()
    }
    function selectAll() {
        chosen = (selected.length === available.length ? [] : available.map(t => t.id))
    }
    onSharedChanged: { chosen = []; restartBrowsers = false }
    onActiveChanged: if (active && !modalOpen) backend.refresh()

    Connections {
        target: backend
        function onChanged() {
            if (!backend.operation && refreshButton.requested) {
                refreshButton.requested = false
                refreshed.restart()
            }
        }
        function onInstalled() { win.restartBrowsers = false; win.chosen = []; scroller.contentY = 0 }
    }

    Shortcut { sequence: "Ctrl+Q"; onActivated: win.close() }
    Shortcut { sequence: "Ctrl+W"; onActivated: win.close() }
    Shortcut { sequence: "Ctrl+L"; enabled: !win.modalOpen; onActivated: win.focusSource() }
    Shortcut { sequence: "Ctrl+1"; enabled: !win.modalOpen; onActivated: win.switchPage(false) }
    Shortcut { sequence: "Ctrl+2"; enabled: !win.modalOpen; onActivated: win.switchPage(true) }
    Shortcut { sequence: "Ctrl+R"; enabled: !win.modalOpen; onActivated: win.refreshProfiles() }
    Shortcut { sequence: "Ctrl+B"; enabled: !win.managed && !win.modalOpen && !win.busy; onActivated: win.selectAll() }
    Shortcut { sequence: "Ctrl+S"; enabled: win.loaded && !win.managed && !win.modalOpen; onActivated: downloads.show(win.cert) }
    Shortcut { sequence: "Ctrl+Return"; enabled: !win.managed && !win.modalOpen; onActivated: win.openReview() }
    Shortcut { sequence: "F1"; enabled: !win.modalOpen || help.visible; onActivated: help.visible ? help.close() : help.open() }
    Shortcut { sequence: "Ctrl+?"; enabled: !win.modalOpen || help.visible; onActivated: help.visible ? help.close() : help.open() }

    component Txt: Label {
        color: win.fg
        textFormat: Text.PlainText
        font.pixelSize: win.unit + 3
        wrapMode: Text.Wrap
        verticalAlignment: Text.AlignVCenter
    }
    component Hint: Txt {
        color: win.muted
        font.pixelSize: win.unit + 2
    }
    component Rule: Rectangle {
        Layout.fillWidth: true
        implicitHeight: 1
        color: win.line
    }
    component Btn: AbstractButton {
        id: btn
        property string symbol
        property string tip
        property bool primary: false
        property bool glow: false
        property bool flat: false
        property bool selected: false
        property bool danger: false
        property int pad: flat ? 8 : 16
        property color textColor: !enabled && !glow ? win.muted : primary ? theme.accentForeground : danger ? win.bad :
                                  flat || selected ? win.accent : win.fg
        implicitHeight: Math.max(flat ? 34 : 43, caption.implicitHeight + 14)
        implicitWidth: caption.implicitWidth + 2*pad
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus
        Accessible.name: text || tip
        ToolTip.visible: hovered && tip.length > 0
        ToolTip.delay: 500
        ToolTip.text: tip
        background: Rectangle {
            radius: theme.radius
            border.width: btn.visualFocus ? 2 : btn.primary || btn.flat ? 0 : 1
            border.color: btn.visualFocus ? (btn.primary ? win.fg : win.accent) : btn.hovered ? win.accent : win.line
            color: btn.primary ? (!btn.enabled && !btn.glow ? win.blend(win.bg, win.fg,.12) :
                          win.blend(win.accent, theme.accentForeground, btn.down ? .2 : btn.hovered ? .1 : 0))
                  : btn.hovered || btn.down || btn.selected ? win.blend(win.bg,win.accent,btn.down ? .2 : .11)
                  : btn.flat ? "transparent" : win.panel
            // Concentric strokes also render on the software Qt Quick backend.
            Repeater {
                model: btn.glow ? 12 : 0
                delegate: Rectangle {
                    required property int index
                    anchors.fill: parent
                    anchors.margins: -index - 1
                    radius: theme.radius + index + 1
                    color: "transparent"
                    border.color: Qt.rgba(win.accent.r, win.accent.g, win.accent.b, .34 * Math.pow(1 - index/12, 2))
                }
            }
            Behavior on color { ColorAnimation { duration: 110 } }
        }
        contentItem: Item {
            implicitWidth: caption.implicitWidth
            implicitHeight: caption.implicitHeight
            Row {
                id: caption
                anchors.centerIn: parent
                spacing: 8
                Glyph {
                    visible: !!btn.symbol
                    symbol: btn.symbol
                    ink: btn.textColor
                    width: 19; height: 19
                    anchors.verticalCenter: parent.verticalCenter
                    scale: win.rtl && btn.symbol === "arrow" ? -1 : 1
                }
                Txt {
                    visible: !!btn.text
                    text: btn.text
                    font.pixelSize: win.unit + (btn.flat ? 2 : 3)
                    font.weight: Font.DemiBold
                    color: btn.textColor
                    anchors.verticalCenter: parent.verticalCenter
                }
            }
        }
    }
    component Section: RowLayout {
        id: sectionTitle
        property string number
        property string title
        spacing: 12
        Rectangle {
            implicitWidth: win.unit + 18; implicitHeight: width
            color: win.blend(win.bg, win.accent, .13)
            radius: Math.min(theme.radius,4)
            Txt {
                anchors.centerIn: parent
                text: sectionTitle.number
                font.family: "monospace"
                font.pixelSize: win.unit + 1
                font.bold: true
                color: win.accent
            }
        }
        Txt {
            Layout.fillWidth: true
            font.pixelSize: win.unit + 10
            font.weight: Font.DemiBold
            text: sectionTitle.title
        }
    }
    component Box: Rectangle {
        property bool active
        implicitWidth: 22
        implicitHeight: 22
        radius: Math.min(4, theme.radius)
        color: active ? win.accent : "transparent"
        border.color: active ? win.accent : win.blend(win.fg,win.bg,.5)
        border.width: active ? 0 : 1
        Glyph { visible: parent.active; symbol: "check"; anchors.centerIn: parent; width: 16; height: 16; ink: theme.accentForeground }
    }
    component RestartOption: AbstractButton {
        id: option
        Layout.fillWidth: true
        implicitHeight: Math.max(34, restartLabel.implicitHeight + 8)
        enabled: !win.busy && !win.unknownOwner
        hoverEnabled: true
        checked: win.restartBrowsers && !win.unknownOwner
        text: qsTr("Restart selected browsers if running")
        Accessible.name: text
        Accessible.role: Accessible.CheckBox
        Accessible.checked: checked
        onClicked: win.restartBrowsers = !win.restartBrowsers
        background: Rectangle {
            color: "transparent"
            border.width: option.visualFocus ? 1 : 0
            border.color: win.accent
            radius: 4
        }
        contentItem: RowLayout {
            spacing: 10
            Box { active: option.checked }
            Hint {
                id: restartLabel
                Layout.fillWidth: true
                text: option.text
                color: option.hovered || option.checked ? win.fg : win.muted
            }
        }
    }
    component Status: RowLayout {
        id: status
        required property string caption
        required property string value
        required property color tone
        Layout.fillWidth: true
        spacing: 7
        Rectangle { implicitWidth: 7; implicitHeight: 7; radius: 4; color: status.tone }
        Hint { text: status.caption }
        Txt { text: status.value; color: status.tone; font.weight: Font.DemiBold; Layout.fillWidth: true; font.pixelSize: win.unit + 2 }
    }
    component WarmNotice: RowLayout {
        Layout.fillWidth: true
        spacing: 12
        visible: !!win.warm && (win.managed || !win.restarting)
        Hint {
            Layout.fillWidth: true
            text: qsTr("Omarchy keeps %1 running so it opens faster. Quit it to update certificates.").arg(win.warm?.name || "")
        }
        Btn {
            objectName: win.managed ? "pauseManaged" : "pauseBrowser"
            text: qsTr("Quit background browser")
            enabled: !win.busy
            onClicked: {
                win.pauseTarget = win.warm
                prewarmSheet.open()
            }
        }
    }
    component HashView: ColumnLayout {
        id: hashView
        required property string hash
        spacing: 5
        Layout.fillWidth: true
        RowLayout {
            Layout.fillWidth: true
            Hint { Layout.fillWidth: true; text: qsTr("SHA-256 fingerprint") }
            Btn {
                id: copyHash
                flat: true
                symbol: copied.running ? "check" : "copy"
                tip: qsTr("Copy fingerprint")
                onClicked: { backend.copy(hashView.hash.toUpperCase()); copied.restart() }
                Timer { id: copied; interval: 1500 }
            }
        }
        Txt {
            Layout.fillWidth: true
            LayoutMirroring.enabled: false
            text: win.fp(hashView.hash)
            font.family: "monospace"
            font.pixelSize: win.unit + 1
            lineHeight: 1.25
            color: win.fg
            wrapMode: Text.WordWrap
        }
    }
    component Detail: ColumnLayout {
        property string caption
        property string value
        Layout.fillWidth: true
        spacing: 4
        Hint { text: parent.caption; Layout.fillWidth: true }
        Txt {
            text: parent.value || "—"
            Layout.fillWidth: true
            font.weight: Font.DemiBold
            maximumLineCount: 4
            elide: Text.ElideRight
            ToolTip.visible: hover.hovered && truncated
            ToolTip.text: text
            HoverHandler { id: hover }
        }
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rtl
        LayoutMirroring.childrenInherit: true
        Rectangle {
            id: header
            anchors.top: parent.top
            width: parent.width
            height: win.unit + 62
            color: win.sunken
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: win.margin
                anchors.rightMargin: win.margin
                spacing: 12
                Image { source: "qrc:/omacertinstall.svg"; sourceSize.width: 80; Layout.preferredWidth: 38; Layout.preferredHeight: 38 }
                Txt {
                    visible: win.width > 610 + Math.max(0, win.unit-12)*27
                    text: "OmaCertInstall"
                    font.weight: Font.Bold
                    font.pixelSize: win.unit + 10
                    font.letterSpacing: -.55
                }
                Item { Layout.fillWidth: true }
                Repeater {
                    model: [qsTr("Install"), qsTr("Dashboard")]
                    delegate: Btn {
                        id: tab
                        required property int index
                        required property string modelData
                        objectName: "tab" + index
                        selected: index === Number(win.managed)
                        text: modelData
                        flat: true
                        pad: 14
                        textColor: selected ? win.accent : win.muted
                        symbol: index ? "dashboard" : "add"
                        onClicked: win.switchPage(index === 1)
                        background: Rectangle {
                            radius: theme.radius
                            color: tab.hovered || tab.visualFocus || tab.selected ? win.blend(header.color,win.accent,.12) : "transparent"
                            border.width: tab.visualFocus ? 1 : 0
                            border.color: win.accent
                        }
                    }
                }
                Rectangle { color: win.line; implicitWidth: 1; implicitHeight: 24 }
                Btn { flat: true; symbol: "keyboard"; textColor: win.muted; tip: qsTr("Keyboard shortcuts"); onClicked: help.open() }
            }
            Rule { anchors.bottom: parent.bottom; width: parent.width }
        }
        Flickable {
            id: scroller
            anchors { top: header.bottom; bottom: parent.bottom; left: parent.left; right: parent.right }
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            contentWidth: width
            contentHeight: body.height + 2*win.margin
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
            ColumnLayout {
                id: body
                width: Math.min(1140, scroller.width - 2*win.margin)
                anchors.horizontalCenter: parent.horizontalCenter
                y: win.margin
                spacing: 22
                Rectangle {
                    visible: !!backend.error || !!backend.notice
                    Layout.fillWidth: true
                    color: win.blend(win.bg, backend.error ? win.bad : win.good, .1)
                    radius: theme.radius
                    implicitHeight: alerts.implicitHeight + 22
                    RowLayout {
                        id: alerts
                        anchors.fill: parent
                        anchors.margins: 11
                        spacing: 12
                        Glyph { symbol: backend.error ? "info" : "check"; ink: backend.error ? win.bad : win.good }
                        Txt {
                            Layout.fillWidth: true
                            text: [backend.notice,backend.error].filter(Boolean).join("\n")
                            font.pixelSize: win.unit+2
                        }
                        Btn { symbol: "close"; tip: qsTr("Dismiss"); flat: true; onClicked: backend.dismiss() }
                    }
                }

                GridLayout {
                    visible: !win.managed
                    Layout.fillWidth: true
                    columns: win.narrow ? 1 : 2
                    columnSpacing: 36
                    rowSpacing: 24
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.preferredWidth: 520
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignTop
                        spacing: 0
                        Section { number: "01"; title: qsTr("Certificate source"); Layout.fillWidth: true }
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.topMargin: 20
                            spacing: 10
                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: Math.max(50,win.unit+36)
                                radius: theme.radius
                                color: win.sunken
                                border.color: source.activeFocus ? win.accent : win.line
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 14; anchors.rightMargin: 8
                                    spacing: 10
                                    Glyph { symbol: "globe"; ink: win.muted }
                                    TextInput {
                                        id: source
                                        objectName: "source"
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        Layout.minimumWidth: 70
                                        Layout.preferredWidth: 130
                                        LayoutMirroring.enabled: false
                                        verticalAlignment: TextInput.AlignVCenter
                                        font.pixelSize: win.unit+3
                                        font.family: "monospace"
                                        text: backend.initialUrl
                                        color: win.fg
                                        clip: true
                                        maximumLength: 8192
                                        selectByMouse: true
                                        selectionColor: win.accent
                                        selectedTextColor: theme.accentForeground
                                        activeFocusOnTab: true
                                        readOnly: win.busy && backend.operation !== "refresh"
                                        Accessible.name: qsTr("Source URL")
                                        onAccepted: win.fetchNow()
                                        onTextEdited: backend.clear()
                                        Hint {
                                            anchors.verticalCenter: parent.verticalCenter
                                            width: source.width
                                            elide: Text.ElideRight
                                            maximumLineCount: 1
                                            visible: !source.text
                                            font.family: "monospace"
                                            text: "https://nas.home.arpa"
                                        }
                                    }
                                    Btn {
                                        visible: source.text.length > 0 && !source.readOnly
                                        symbol: "close";flat: true;tip: qsTr("Clear URL");textColor: win.muted
                                        onClicked: { source.clear(); backend.clear(); source.forceActiveFocus() }
                                    }
                                }
                            }
                            Btn {
                                objectName: "fetch"
                                implicitHeight: Math.max(50,win.unit+36)
                                primary: true
                                enabled: !win.busy
                                symbol: "fetch"
                                text: win.fetching ? qsTr("Fetching…") : qsTr("Fetch")
                                onClicked: source.text.trim() ? win.fetchNow() : win.focusSource()
                            }
                        }
                        Hint {
                            Layout.fillWidth: true; Layout.topMargin: 12
                            readonly property bool prompt: win.selected.length > 0 && !win.loaded && !win.fetching
                            color: prompt ? win.accent : win.muted
                            text: prompt ? qsTr("Fetch a certificate to enable review.") :
                                  qsTr("Use an HTTPS URL, hostname or IP address. Include the port if needed.")
                        }
                        Rule { Layout.topMargin: win.targets.length > 3 ? 18 : 28; Layout.bottomMargin: win.targets.length > 3 ? 15 : 25 }
                        RowLayout {
                            Layout.fillWidth: true
                            Section { number: "02"; title: qsTr("Browsers"); Layout.fillWidth: true }
                            Btn {
                                flat: true; visible: win.available.length > 1
                                enabled: !win.busy
                                text: win.selected.length === win.available.length ? qsTr("Clear all") : qsTr("Select all")
                                onClicked: win.selectAll()
                            }
                            Btn {
                                id: refreshButton
                                objectName: "refreshBrowsers"
                                property bool requested: false
                                flat: true
                                symbol: refreshed.running && !requested ? "check" : "refresh"
                                textColor: refreshed.running ? win.good : win.muted
                                tip: qsTr("Refresh browsers")
                                onClicked: win.refreshProfiles()
                                Timer { id: refreshed; interval: 1200 }
                            }
                        }
                        RestartOption {
                            objectName: "restartBrowsers"
                            visible: !win.shared && win.available.length > 0
                            Layout.topMargin: 4
                        }
                        Hint {
                            visible: win.shared || !win.targets.some(t => t.ready)
                            Layout.fillWidth: true; Layout.topMargin: 9; Layout.bottomMargin: 8
                            text: win.shared && win.targets.some(t => t.shared) ? qsTr("This certificate could act as an issuer. Shared NSS trusts only this server certificate across apps using your account’s NSS database.") :
                                  win.targets.length ? qsTr("Open Instructions for manual setup, or open a supported profile and refresh.") :
                                  qsTr("No compatible profiles found. Open a supported browser once and refresh.")
                        }
                        Repeater {
                            model: win.targets
                            delegate: AbstractButton {
                                id: browser
                                required property var modelData
                                objectName: "target-" + modelData.id
                                Layout.fillWidth: true
                                Layout.topMargin: 10
                                implicitHeight: win.targets.length > 3 ? Math.max(58, browserInfo.implicitHeight + 14) : Math.max(64, browserInfo.implicitHeight + 20)
                                readonly property bool manual: !!modelData.reason && !modelData.ready
                                readonly property bool recorded: win.saved(modelData.id)
                                readonly property bool picked: win.chosen.includes(modelData.id) && !recorded
                                enabled: manual || (modelData.ready && !recorded && !win.busy)
                                hoverEnabled: true
                                Accessible.name: modelData.name + " " + (manual ? qsTr("Instructions") : modelData.profile)
                                Accessible.description: modelData.reason
                                Accessible.role: manual ? Accessible.Button : Accessible.CheckBox
                                Accessible.checked: picked || win.history(modelData.id)?.store === "present"
                                ToolTip.visible: !manual && hovered
                                ToolTip.delay: 850
                                ToolTip.text: modelData.database + (modelData.lockPid ? "\nPID " + modelData.lockPid : "")
                                onClicked: {
                                    if (manual) guide.show(modelData)
                                    else win.chosen = picked ? win.chosen.filter(i => i !== modelData.id) : win.chosen.concat([modelData.id])
                                }
                                background: Rectangle {
                                    color: browser.picked ? win.blend(win.bg,win.accent,.105) :
                                           browser.hovered ? win.blend(win.bg,win.fg,.09) : win.panel
                                    border.color: browser.picked || browser.visualFocus ? win.accent : win.line
                                    border.width: browser.visualFocus ? 2 : 1
                                    radius: theme.radius
                                    Behavior on color { ColorAnimation { duration: 110 } }
                                }
                                contentItem: RowLayout {
                                    spacing: 14
                                    Item { implicitWidth: 2 }
                                    Image {
                                        Layout.preferredWidth: 33; Layout.preferredHeight: 33
                                        sourceSize: Qt.size(96,96)
                                        source: browser.modelData.shared ? "qrc:/omacertinstall.svg" : "image://browser/" + browser.modelData.icon
                                    }
                                    ColumnLayout {
                                        id: browserInfo
                                        Layout.fillWidth: true; spacing: 2
                                        Txt { text: browser.modelData.name; horizontalAlignment: Text.AlignLeft; font.weight: Font.DemiBold; font.pixelSize: win.unit+4; Layout.fillWidth: true }
                                        Hint {
                                            Layout.fillWidth: true
                                            font.pixelSize: win.unit+1
                                            text: browser.modelData.reason || (browser.modelData.unavailable ? qsTr("Cannot check this profile’s lock. Check file permissions.") :
                                                !browser.modelData.ready ? qsTr("Open the browser once, then refresh") :
                                                browser.modelData.profile === "Default" ? qsTr("Default profile") : browser.modelData.profile)
                                        }
                                    }
                                    Hint {
                                        objectName: "status-" + browser.modelData.id
                                        visible: browser.recorded || (browser.modelData.ready && !browser.modelData.shared)
                                        text: browser.recorded && win.history(browser.modelData.id)?.store === "present" ? qsTr("Installed") :
                                              browser.recorded && !browser.modelData.running ? qsTr("Check dashboard") :
                                              !browser.modelData.running ? qsTr("Ready") :
                                              browser.modelData.prewarmed ? qsTr("Running in background") :
                                              browser.modelData.lockPid ? qsTr("In use · PID %1").arg(String(browser.modelData.lockPid)) :
                                              qsTr("In use")
                                        font.pixelSize: win.unit+1
                                        color: browser.modelData.running ? win.muted : browser.recorded && win.history(browser.modelData.id)?.store !== "present" ? win.caution : win.good
                                    }
                                    RowLayout {
                                        visible: browser.manual; spacing: 5
                                        Txt { text: qsTr("Instructions"); color: win.accent; font.pixelSize: win.unit+2; font.weight: Font.DemiBold }
                                        Glyph { symbol: "arrow"; ink: win.accent; scale: win.rtl ? -1 : 1; implicitWidth: 16; implicitHeight: 16 }
                                    }
                                    Box { visible: !browser.manual; active: browser.picked || win.history(browser.modelData.id)?.store === "present"; opacity: browser.modelData.ready ? 1 : .38 }
                                    Item { implicitWidth: 2 }
                                }
                            }
                        }
                        WarmNotice { Layout.topMargin: 12 }
                        Hint {
                            visible: !win.restarting && win.selected.some(t => t.running && !t.prewarmed)
                            Layout.topMargin: 12
                            Layout.fillWidth: true
                            text: win.unknownOwner ? qsTr("Could not verify the browser process. Quit it manually and try again.") :
                                  qsTr("Choose Exit or Quit in the browser menu. Background processes can keep a profile in use after its windows close.")
                            color: win.accent
                        }
                        Btn {
                            id: review
                            objectName: "review"
                            Layout.fillWidth: true; Layout.topMargin: 24
                            implicitHeight: 50
                            primary: true; symbol: "shield"
                            glow: win.selected.length > 0 && backend.operation !== "install"
                            enabled: win.canReview
                            text: backend.operation === "install" ? qsTr("Installing…") : qsTr("Review & install")
                            onClicked: win.openReview()
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredWidth: 438
                        implicitHeight: preview.implicitHeight + 48
                        radius: theme.radius
                        color: win.sunken
                        border.color: win.line
                        ColumnLayout {
                            id: preview
                            anchors.fill: parent
                            anchors.margins: 24
                            spacing: 18
                            RowLayout {
                                spacing: 10
                                Glyph { symbol: "certificate"; ink: win.accent; implicitWidth: 23; implicitHeight: 23 }
                                Txt { text: qsTr("Certificate preview"); Layout.fillWidth: true; font.weight: Font.DemiBold; font.pixelSize: win.unit+6 }
                                Btn {
                                    visible: win.loaded; flat: true
                                    text: pemTimer.running ? qsTr("Copied") : qsTr("Copy PEM")
                                    onClicked: { backend.copyPem(); pemTimer.restart() }
                                    Timer { id: pemTimer; interval: 1600 }
                                }
                            }
                            Rule {}
                            ColumnLayout {
                                visible: !win.loaded
                                Layout.fillHeight: true; Layout.fillWidth: true
                                spacing: 0
                                Item { Layout.fillHeight: true; implicitHeight: 16 }
                                ServerArt {
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.preferredWidth: 328; Layout.preferredHeight: 228
                                }
                                Txt {
                                    Layout.topMargin: 20; Layout.fillWidth: true
                                    text: win.fetching ? qsTr("Connecting to device…") : qsTr("No certificate yet")
                                    horizontalAlignment: Text.AlignHCenter
                                    font.pixelSize: win.unit+9; font.weight: Font.DemiBold
                                }
                                Hint {
                                    Layout.fillWidth: true; Layout.topMargin: 9; Layout.leftMargin: 28; Layout.rightMargin: 28
                                    horizontalAlignment: Text.AlignHCenter
                                    text: win.fetching ? qsTr("Reading the public certificate over TLS.") :
                                          qsTr("Fetch a certificate to see its identity, expiry date and fingerprint here.")
                                    lineHeight: 1.25
                                }
                                Item { Layout.fillHeight: true; implicitHeight: 18 }
                            }
                            ColumnLayout {
                                visible: win.loaded; Layout.fillWidth: true; Layout.fillHeight: true
                                spacing: 16
                                ColumnLayout {
                                    Layout.fillWidth: true; spacing: 6
                                    Txt { text: win.cert.host || ""; font.pixelSize: win.unit+11; font.bold: true; Layout.fillWidth: true }
                                    Hint {
                                        Layout.fillWidth: true
                                        text: win.cert.selfSigned ? qsTr("Self-signed certificate") : qsTr("Issuer-signed certificate")
                                        color: win.accent
                                    }
                                }
                                Detail { caption: qsTr("Issued by"); value: win.cert.issuer || "" }
                                Detail { caption: qsTr("Subject alternative names"); value: win.cert.names || "" }
                                RowLayout {
                                    Layout.fillWidth: true; spacing: 16
                                    Detail { caption: qsTr("Valid from"); value: win.formatDate(win.cert.start) }
                                    Detail { caption: qsTr("Expires"); value: win.formatDate(win.cert.expiry) }
                                }
                                Rule {}
                                HashView { hash: win.cert.sha256 || "" }
                                Btn {
                                    objectName: "download"
                                    Layout.fillWidth: true; symbol: "fetch"
                                    text: qsTr("Download certificate")
                                    onClicked: downloads.show(win.cert)
                                }
                                Item { Layout.fillHeight: true }
                                RowLayout {
                                    spacing: 10
                                    Glyph { symbol: "info"; ink: win.cert.problem ? win.bad : win.muted; Layout.alignment: Qt.AlignTop }
                                    Hint {
                                        Layout.fillWidth: true
                                        color: win.cert.problem ? win.bad : win.muted
                                        text: win.cert.problem || qsTr("Check the fingerprint on your device before trusting this certificate.")
                                    }
                                }
                            }
                        }
                    }
                }
                ColumnLayout {
                    visible: win.managed
                    Layout.fillWidth: true
                    spacing: 16
                    GridLayout {
                        Layout.fillWidth: true
                        columns: win.narrow ? 1 : 2
                        rowSpacing: 12
                        Txt {
                            Layout.fillWidth: true
                            text: qsTr("Certificate health")
                            font.pixelSize: win.unit + 15
                            font.bold: true
                        }
                        RowLayout {
                            spacing: 10
                            Btn {
                                objectName: "alertsButton"
                                symbol: "bell"
                                text: backend.alertMode ? qsTr("Alerts on") : qsTr("Alerts")
                                selected: backend.alertMode > 0
                                enabled: !win.busy
                                onClicked: { reminders.choice = backend.alertMode; reminders.open() }
                            }
                            Btn {
                                objectName: "checkAll"
                                primary: true
                                symbol: "refresh"
                                text: backend.operation === "audit" ? qsTr("Checking…") : qsTr("Check all")
                                tip: qsTr("Check each saved HTTPS address and browser rule")
                                enabled: !win.busy && backend.records.length > 0
                                onClicked: { win.filter = 0; backend.audit() }
                            }
                        }
                    }
                    GridLayout {
                        Layout.fillWidth: true
                        columns: win.narrow ? 2 : 4
                        uniformCellWidths: true
                        columnSpacing: 12
                        rowSpacing: 12
                        Repeater {
                            model: [qsTr("All records"), qsTr("Rule present"), qsTr("Expires soon"), qsTr("Needs review")]
                            delegate: AbstractButton {
                                id: metric
                                required property int index
                                required property string modelData
                                readonly property color tone: [win.accent,win.good,win.caution,win.bad][index]
                                readonly property int count: backend.records.filter(r => win.matches(r, index)).length
                                objectName: "metric" + index
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                implicitHeight: Math.max(88, metricRow.implicitHeight + 30)
                                Accessible.name: modelData + " " + count
                                Accessible.role: Accessible.RadioButton
                                Accessible.checked: win.filter === index
                                hoverEnabled: true
                                onClicked: win.filter = index
                                background: Rectangle {
                                    radius: theme.radius
                                    color: win.filter === metric.index || metric.hovered ? win.blend(win.bg,metric.tone,.09) : win.panel
                                    border.color: win.filter === metric.index || metric.visualFocus ? metric.tone : win.line
                                    border.width: metric.visualFocus ? 2 : 1
                                }
                                contentItem: RowLayout {
                                    id: metricRow
                                    spacing: 12
                                    Item { implicitWidth: 3 }
                                    Rectangle {
                                        visible: win.unit < 17
                                        implicitWidth: 38; implicitHeight: 38
                                        color: win.blend(win.bg,metric.tone,.15)
                                        radius: Math.min(theme.radius,13)
                                        Glyph {
                                            symbol: ["manage","shield","clock","info"][metric.index]
                                            ink: metric.tone
                                            anchors.centerIn: parent
                                        }
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true; spacing: 1
                                        Txt { text: metric.count; font.pixelSize: win.unit+15; font.bold: true }
                                        Hint { text: metric.modelData; Layout.fillWidth: true }
                                    }
                                    Item { implicitWidth: 1 }
                                }
                            }
                        }
                    }
                    WarmNotice {}
                    RowLayout {
                        Layout.fillWidth: true; Layout.topMargin: 8
                        Txt { text: qsTr("Managed certificates"); font.bold: true; font.pixelSize: win.unit + 7; Layout.fillWidth: true }
                        Btn {
                            objectName: "refreshRecords"
                            flat: true; symbol: "refresh"; text: qsTr("Refresh")
                            tip: qsTr("Refresh local records and browser rules")
                            enabled: !win.busy; onClicked: backend.refresh()
                        }
                    }
                    ColumnLayout {
                        visible: !backend.records.length && !backend.damaged.length
                        Layout.alignment: Qt.AlignHCenter; spacing: 10
                        ServerArt { Layout.alignment: Qt.AlignHCenter; Layout.preferredHeight: win.narrow ? 92 : 136; Layout.preferredWidth: win.narrow ? 132 : 196 }
                        Txt { text: qsTr("No installations yet"); font.pixelSize: win.unit+9; font.bold: true; Layout.alignment: Qt.AlignHCenter }
                        Btn { text: qsTr("Add a certificate"); symbol: "add"; primary: true; Layout.alignment: Qt.AlignHCenter; onClicked: win.focusSource() }
                    }
                    Hint {
                        visible: backend.records.length > 0 && !entries.count
                        text: qsTr("No records in this group.")
                        Layout.fillWidth: true
                    }
                    // Stays until the file is dealt with, as the browser may
                    // still trust what the record was for.
                    Repeater {
                        model: backend.damaged
                        delegate: Rectangle {
                            id: broken
                            required property var modelData
                            required property int index
                            objectName: "damaged" + index
                            Layout.fillWidth: true
                            radius: theme.radius; color: win.blend(win.bg, win.bad, .1)
                            implicitHeight: brokenInfo.implicitHeight + 28
                            RowLayout {
                                id: brokenInfo
                                anchors.fill: parent; anchors.margins: 14; spacing: 12
                                Glyph { symbol: "info"; ink: win.bad; Layout.alignment: Qt.AlignTop }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 8
                                    Txt { Layout.fillWidth: true; text: broken.modelData.problem; font.pixelSize: win.unit+2 }
                                    Txt {
                                        Layout.fillWidth: true
                                        LayoutMirroring.enabled: false
                                        text: broken.modelData.file
                                        font.family: "monospace"
                                        font.pixelSize: win.unit + 1
                                        wrapMode: Text.WrapAnywhere
                                    }
                                }
                                Btn {
                                    flat: true
                                    symbol: pathCopied.running ? "check" : "copy"
                                    tip: qsTr("Copy file path")
                                    onClicked: { backend.copy(broken.modelData.file); pathCopied.restart() }
                                    Timer { id: pathCopied; interval: 1500 }
                                }
                            }
                        }
                    }
                    Repeater {
                        id: entries
                        model: backend.records.filter(r => win.matches(r, win.filter))
                        delegate: Rectangle {
                            id: entry
                            required property var modelData
                            required property int index
                            readonly property var item: modelData
                            readonly property var target: backend.targets.find(t => t.id === item.target)
                            readonly property bool blocked: !!target?.running
                            readonly property bool missing: item.store === "missing"
                            property bool expanded: false
                            Layout.fillWidth: true
                            radius: theme.radius; color: win.sunken; border.color: win.line
                            implicitHeight: entryInfo.implicitHeight + 36
                            ColumnLayout {
                                id: entryInfo
                                anchors.fill: parent; anchors.margins: 18; spacing: 13
                                RowLayout {
                                    Layout.fillWidth: true; spacing: 12
                                    Image {
                                        Layout.preferredWidth: 29; Layout.preferredHeight: 29
                                        sourceSize: Qt.size(80,80)
                                        source: entry.target?.icon ? "image://browser/" + entry.target.icon : "qrc:/omacertinstall.svg"
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true; spacing: 2
                                        Txt { Layout.fillWidth: true; text: entry.item.host; font.pixelSize: win.unit+7; font.bold: true }
                                        Hint { Layout.fillWidth: true; text: entry.item.label }
                                    }
                                    Btn {
                                        visible: !win.narrow
                                        text: qsTr("Recheck"); symbol: "refresh"; enabled: !win.busy
                                        onClicked: win.recheck(entry.item)
                                    }
                                    Btn {
                                        objectName: "remove" + entry.index
                                        text: qsTr("Remove"); symbol: "trash"; danger: true
                                        enabled: !win.busy && entry.item.store === "present"
                                        onClicked: { win.pending = entry.item; deletion.open() }
                                    }
                                }
                                Rule {}
                                GridLayout {
                                    Layout.fillWidth: true
                                    columns: win.narrow ? 1 : 3
                                    columnSpacing: 16; rowSpacing: 7
                                    Status {
                                        caption: qsTr("Device")
                                        value: entry.item.server === "match" ? qsTr("Matches") :
                                               entry.item.server === "changed" ? qsTr("Fingerprint changed") :
                                               entry.item.server === "unreachable" ? qsTr("Unreachable") : qsTr("Unchecked")
                                        tone: entry.item.server === "match" ? win.good : entry.item.server === "unchecked" ? win.muted : win.bad
                                    }
                                    Status {
                                        caption: qsTr("Browser rule")
                                        value: entry.item.store === "present" ? qsTr("Present") : entry.missing ? qsTr("Missing") :
                                               entry.item.store === "changed" ? qsTr("Modified") :
                                               entry.target?.prewarmed ? qsTr("Running in background") : entry.blocked ? qsTr("In use · unchecked") : qsTr("Unchecked")
                                        tone: entry.item.store === "present" ? win.good : entry.item.store === "unchecked" ? win.muted : win.bad
                                    }
                                    Status {
                                        caption: entry.item.days ? qsTr("Expires") : qsTr("Expired")
                                        value: win.formatDate(entry.item.expiry)
                                        tone: entry.item.days <= 0 ? win.bad : entry.item.days <= 30 ? win.caution : win.fg
                                    }
                                }
                                Hint {
                                    visible: !!text
                                    Layout.fillWidth: true
                                    text: entry.missing ? qsTr("The saved rule is missing. Recheck the device and review the certificate to reinstall.") :
                                          entry.item.store === "changed" ? qsTr("This rule changed outside the app. Inspect it in the browser.") :
                                          entry.blocked && !entry.target?.prewarmed ? qsTr("Quit the browser to check or remove its rule.") : entry.item.problem
                                }
                                RowLayout {
                                    Layout.fillWidth: true
                                    Hint {
                                        Layout.fillWidth: true
                                        text: entry.item.checkedAt ? qsTr("Checked %1").arg(entry.item.checkedAt.toLocaleString(Qt.locale(), Locale.ShortFormat)) :
                                                                      qsTr("Use Check all to contact saved devices.")
                                        font.pixelSize: win.unit + 1
                                    }
                                    Btn {
                                        visible: win.narrow
                                        flat: true; symbol: "refresh"; tip: qsTr("Recheck"); enabled: !win.busy
                                        onClicked: win.recheck(entry.item)
                                    }
                                    Btn {
                                        objectName: "details" + entry.index
                                        flat: true; symbol: "certificate"
                                        text: entry.expanded ? qsTr("Hide details") : qsTr("Details")
                                        onClicked: entry.expanded = !entry.expanded
                                    }
                                }
                                HashView { visible: entry.expanded; hash: entry.item.sha256 }
                                Btn {
                                    objectName: "downloadSaved" + entry.index
                                    visible: entry.expanded; symbol: "fetch"; flat: true
                                    text: qsTr("Download saved certificate")
                                    onClicked: downloads.show(entry.item)
                                }
                                Hint { visible: entry.expanded && entry.item.server === "changed"; text: qsTr("Now served by the device") }
                                HashView { visible: entry.expanded && entry.item.server === "changed"; hash: entry.item.serverSha256 }
                            }
                        }
                    }
                }
            }
        }
    }

    component Sheet: Popup {
        id: sheet
        default property alias sheetChildren: scroll.contentData
        anchors.centerIn: Overlay.overlay
        width: Math.min(540,win.width-42)
        height: Math.min(scroll.contentHeight + 2*padding,win.height-36)
        focus: true; modal: true
        padding: 26
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        background: Rectangle {
            color: win.bg; border.color: win.line; radius: theme.radius
        }
        Overlay.modal: Rectangle { color: "#98050911" }
        contentItem: ScrollView {
            id: scroll
            clip: true
            LayoutMirroring.enabled: win.rtl
            LayoutMirroring.childrenInherit: true
            contentWidth: availableWidth
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        }
    }
    Sheet {
        id: guide
        property var browser: ({})
        property bool linkError: false
        readonly property string family: (browser.id || "").toLowerCase()
        readonly property bool ladybird: family.includes("ladybird")
        readonly property bool firefox: /firefox|zen-browser|zen_browser|librewolf|floorp|waterfox/.test(family) || family === "zen"
        function show(target) {
            browser = target
            linkError = false
            open()
        }
        ColumnLayout {
            width: guide.availableWidth
            spacing: 15
            RowLayout {
                Txt { Layout.fillWidth: true; font.bold: true; font.pixelSize: win.unit+11; text: qsTr("Certificate setup for %1").arg(guide.browser.name || "") }
                Btn { tip: qsTr("Close"); symbol: "close"; flat: true; onClicked: guide.close() }
            }
            Hint {
                Layout.fillWidth: true
                text: guide.ladybird ? qsTr("Ladybird has no permanent per-site import. The native Linux version uses system trust. Flatpak may have a separate store.") :
                      guide.firefox ? qsTr("In Settings, open Privacy & Security and find Certificates. Check the Servers tab for site exceptions. Options vary by browser.") :
                      qsTr("Look for Certificates in the browser’s security settings. Only import a server certificate if the browser offers trust for that specific site.")
            }
            Hint {
                Layout.fillWidth: true
                text: guide.ladybird ? qsTr("For a private certificate authority, follow the Arch guide with your verified root. For a self-signed device, see Ladybird’s workaround. Its --certificate option replaces the default bundle.") :
                      qsTr("If only an Authorities tab is available, use a verified root from your lab’s certificate authority. Ask the browser vendor about support for single sites.")
            }
            Hint {
                Layout.fillWidth: true; color: win.caution
                text: qsTr("Verify the fingerprint on the device. Never import a downloaded server certificate as a trusted root. System trust can affect other apps.")
            }
            Rule {}
            Repeater {
                model: guide.ladybird ? [
                    [qsTr("Ladybird instructions"), "https://github.com/LadybirdBrowser/ladybird/issues/18819"],
                    [qsTr("Arch Linux system trust"), "https://man.archlinux.org/man/update-ca-trust.8"]
                ] : guide.firefox ? [
                    [qsTr("Firefox certificate errors"), "https://support.mozilla.org/en-US/kb/error-codes-secure-websites"],
                    [qsTr("Firefox private CA setup"), "https://support.mozilla.org/en-US/kb/setting-certificate-authorities-firefox"]
                ] : [[qsTr("Arch Linux system trust"), "https://man.archlinux.org/man/update-ca-trust.8"]]
                delegate: Btn {
                    required property var modelData
                    required property int index
                    objectName: "guideLink" + index
                    flat: true; symbol: "external"
                    text: modelData[0]; tip: modelData[1]
                    onClicked: guide.linkError = !Qt.openUrlExternally(modelData[1])
                }
            }
            Hint { visible: guide.linkError; color: win.bad; text: qsTr("Could not open the link."); Layout.fillWidth: true }
            Btn {
                objectName: "guideDownload"
                Layout.fillWidth: true; primary: true
                text: win.loaded ? qsTr("Download certificate") : qsTr("Enter a certificate source")
                symbol: win.loaded ? "fetch" : "globe"
                onClicked: {
                    guide.close()
                    if (win.loaded) downloads.show(win.cert)
                    else win.focusSource()
                }
            }
        }
    }
    Sheet {
        id: downloads
        property var item: ({})
        property string savedPath: ""
        property string error: ""
        property bool saving: false
        closePolicy: saving ? Popup.NoAutoClose : Popup.CloseOnEscape | Popup.CloseOnPressOutside
        function show(certificate) {
            item = certificate
            savedPath = ""
            error = ""
            open()
        }
        Connections {
            target: backend
            function onDownloadFinished(path, error) {
                downloads.saving = false
                downloads.savedPath = path
                downloads.error = error
            }
        }
        ColumnLayout {
            width: downloads.availableWidth
            spacing: 12
            RowLayout {
                Txt {
                    Layout.fillWidth: true; font.bold: true; font.pixelSize: win.unit+11
                    text: downloads.item.target ? qsTr("Download saved certificate") : qsTr("Download certificate")
                }
                Btn {
                    objectName: "closeDownloads"; tip: qsTr("Close")
                    symbol: "close"; flat: true; enabled: !downloads.saving; onClicked: downloads.close()
                }
            }
            Txt { Layout.fillWidth: true; color: win.accent; text: downloads.item.origin || "" }
            Hint {
                Layout.fillWidth: true
                text: qsTr("Choose a format to save the public certificate to Downloads. No private key is included. Saving a file does not grant trust.")
            }
            HashView { hash: downloads.item.sha256 || "" }
            Rule {}
            Repeater {
                model: [
                    ["pem", qsTr("PEM · Base64 text")],
                    ["crt", qsTr("CRT · PEM for Linux")],
                    ["der", qsTr("DER · Binary X.509")],
                    ["cer", qsTr("CER · DER for Windows")],
                    ["p7b", qsTr("PKCS #7 · One certificate")]
                ]
                delegate: AbstractButton {
                    id: formatRow
                    required property var modelData
                    objectName: "format-" + modelData[0]
                    Layout.fillWidth: true
                    implicitHeight: Math.max(46, formatText.implicitHeight + 16)
                    enabled: !downloads.saving
                    hoverEnabled: true
                    Accessible.name: modelData[1] + " (." + modelData[0] + ")"
                    background: Rectangle {
                        radius: theme.radius
                        color: formatRow.hovered ? win.blend(win.bg, win.accent, .11) : win.panel
                        border.color: formatRow.hovered || formatRow.visualFocus ? win.accent : win.line
                    }
                    contentItem: RowLayout {
                        spacing: 12
                        Item { implicitWidth: 2 }
                        Txt { font.family: "monospace"; color: win.accent; font.bold: true; text: "." + formatRow.modelData[0] }
                        Txt { id: formatText; Layout.fillWidth: true; text: formatRow.modelData[1] }
                        Glyph { symbol: "fetch"; ink: win.accent }
                        Item { implicitWidth: 2 }
                    }
                    onClicked: {
                        downloads.saving = true
                        downloads.savedPath = ""
                        downloads.error = ""
                        backend.download(downloads.item.sha256, downloads.item.target || "", modelData[0])
                    }
                }
            }
            Hint {
                objectName: "downloadStatus"
                visible: !!text; Layout.fillWidth: true
                color: downloads.error ? win.bad : win.good
                text: downloads.error || (downloads.savedPath ? qsTr("Saved to %1").arg(downloads.savedPath) : "")
            }
            Btn {
                visible: !!downloads.savedPath
                text: qsTr("Open Downloads"); flat: true; symbol: "external"
                onClicked: if (!backend.openDownloads()) downloads.error = qsTr("Could not open the folder.")
            }
        }
    }
    Sheet {
        id: reminders
        property int choice: 0
        ColumnLayout {
            width: reminders.availableWidth
            spacing: 14
            Txt { text: qsTr("Desktop notifications"); font.bold: true; font.pixelSize: win.unit+13; Layout.fillWidth: true }
            Hint {
                Layout.fillWidth: true
                text: qsTr("Choose a daily check at 9 AM, even when the app is closed. Click a notification to open the dashboard.")
            }
            Repeater {
                model: [qsTr("Off"), qsTr("Local reminders"), qsTr("Reminders and device checks")]
                delegate: AbstractButton {
                    id: option
                    required property int index
                    required property string modelData
                    objectName: "option" + index
                    Layout.fillWidth: true
                    implicitHeight: optionText.implicitHeight + 26
                    Accessible.role: Accessible.RadioButton
                    Accessible.checked: reminders.choice === index
                    Accessible.name: modelData
                    onClicked: reminders.choice = index
                    background: Rectangle {
                        radius: theme.radius
                        color: reminders.choice === option.index ? win.blend(win.bg,win.accent,.1) : win.panel
                        border.color: reminders.choice === option.index || option.visualFocus ? win.accent : win.line
                    }
                    contentItem: RowLayout {
                        spacing: 12
                        Item { implicitWidth: 2 }
                        Box { active: reminders.choice === option.index }
                        ColumnLayout {
                            id: optionText
                            spacing: 4; Layout.fillWidth: true
                            Txt { text: option.modelData; font.bold: true; Layout.fillWidth: true }
                            Hint {
                                Layout.fillWidth: true
                                text: option.index === 0 ? qsTr("No scheduled checks.") :
                                      option.index === 1 ? qsTr("Check local browser rules and alert 30, 7 and 1 day before expiry and when expired.") :
                                                          qsTr("Also contact saved HTTPS addresses. Alert on changes, two missed checks or recovery.")
                            }
                        }
                        Item { implicitWidth: 2 }
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Btn {
                    objectName: "testAlert"; flat: true; symbol: "bell"
                    text: qsTr("Test"); enabled: !win.busy
                    onClicked: { reminders.close(); backend.testAlert() }
                }
                Item { Layout.fillWidth: true }
                Btn { text: qsTr("Cancel"); onClicked: reminders.close() }
                Btn {
                    objectName: "saveAlerts"; text: qsTr("Save"); primary: true
                    enabled: !win.busy
                    onClicked: { reminders.close(); scroller.contentY = 0; backend.setAlerts(reminders.choice) }
                }
            }
        }
    }
    Sheet {
        id: prewarmSheet
        objectName: "prewarmSheet"
        ColumnLayout {
            width: prewarmSheet.availableWidth
            spacing: 16
            Txt {
                Layout.fillWidth: true
                font.pixelSize: win.unit + 11
                font.bold: true
                text: qsTr("Quit %1?").arg(win.pauseTarget.name || "")
            }
            Txt {
                Layout.fillWidth: true
                text: qsTr("%1 is still running with no windows open. Quitting stops its background tasks and may interrupt downloads.").arg(win.pauseTarget.name || "")
            }
            Hint {
                Layout.fillWidth: true
                text: qsTr("You can reopen it after updating certificates. Your startup settings will stay the same.")
            }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                Btn { text: qsTr("Cancel"); onClicked: prewarmSheet.close() }
                Btn {
                    objectName: "confirmPause"
                    text: qsTr("Quit %1").arg(win.pauseTarget.name || "")
                    primary: true
                    enabled: !win.busy
                    onClicked: {
                        prewarmSheet.close()
                        scroller.contentY = 0
                        backend.pausePrewarm(win.pauseTarget.id, win.pauseTarget.lockPid)
                    }
                }
            }
        }
    }
    Sheet {
        id: confirm
        objectName: "confirm"
        property string reviewed
        readonly property bool changed: reviewed !== win.selectionKey
        ColumnLayout {
            width: confirm.availableWidth
            spacing: 17
            Txt { text: qsTr("Trust this certificate?"); font.pixelSize: win.unit+13; font.bold: true; Layout.fillWidth: true }
            Detail { caption: qsTr("Source"); value: win.cert.origin || "" }
            Detail { caption: qsTr("Install in"); value: win.selected.map(t => t.name + " · " + (t.profile === "Default" ? qsTr("Default profile") : t.profile)).join(", ") }
            Hint {
                Layout.fillWidth: true
                text: win.shared ? qsTr("All apps using this NSS database will trust the exact server certificate for its listed names. It will not be trusted as an issuer.") :
                      qsTr("The selected profiles will trust this certificate for all of its listed names, on any port.")
            }
            RestartOption {
                objectName: "confirmRestart"
                visible: win.needsClose && !win.unknownOwner && !confirm.changed
            }
            Hint {
                objectName: "restartWarning"
                Layout.fillWidth: true
                color: win.caution
                visible: win.needsClose || confirm.changed
                text: confirm.changed ? qsTr("Browser status changed. Cancel and review your selection again.") :
                      win.unknownOwner ? qsTr("Could not verify the browser process. Quit it manually and try again.") :
                      win.restarting ? qsTr("Restarting %1 will close all windows, including those in other profiles. Save your work first. Private tabs and downloads may be lost.").arg(win.restartNames) :
                      qsTr("Quit the selected browsers or enable restart to continue.")
            }
            Rule {}
            HashView { hash: win.cert.sha256 || "" }
            AbstractButton {
                id: verified
                objectName: "verified"
                checkable: true
                Layout.fillWidth: true
                implicitHeight: verification.implicitHeight+14
                Accessible.name: checkText.text
                background: Rectangle { color: "transparent"; border.width: verified.visualFocus ? 1 : 0; border.color: win.accent }
                contentItem: RowLayout {
                    id: verification
                    spacing: 12
                    Box { active: verified.checked }
                    Txt { id: checkText; Layout.fillWidth: true; text: qsTr("I verified this SHA-256 fingerprint on the device.") }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                Btn { text: qsTr("Cancel"); onClicked: confirm.close() }
                Btn {
                    objectName: "install"
                    primary: true; text: win.restarting ? qsTr("Install & restart") : qsTr("Install"); symbol: "shield"
                    enabled: verified.checked && win.canReview && !confirm.changed && (!win.needsClose || win.restarting)
                    onClicked: {
                        confirm.close()
                        scroller.contentY = 0
                        backend.install(win.selected.map(t => t.id), win.cert.sha256, win.restarting)
                    }
                }
            }
        }
    }
    Sheet {
        id: deletion
        objectName: "deletion"
        ColumnLayout {
            width: deletion.availableWidth
            spacing: 17
            Txt { Layout.fillWidth: true; text: qsTr("Remove trust?"); font.pixelSize: win.unit+13; font.bold: true }
            Txt { Layout.fillWidth: true; text: qsTr("Remove the certificate for %1 from %2?").arg(win.pending.host || "").arg(win.pending.label || "") }
            HashView { hash: win.pending.sha256 || "" }
            Hint { Layout.fillWidth: true; text: qsTr("Close the browser first. You may see a certificate warning again on your next visit.") }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                Btn { text: qsTr("Cancel"); onClicked: deletion.close() }
                Btn {
                    objectName: "confirmRemove"; text: qsTr("Remove"); danger: true; symbol: "trash"
                    onClicked: {
                        deletion.close()
                        scroller.contentY = 0
                        backend.remove(win.pending.target,win.pending.sha256)
                    }
                }
            }
        }
    }
    Sheet {
        id: help
        objectName: "help"
        ColumnLayout {
            width: help.availableWidth
            spacing: 16
            RowLayout {
                Txt { text: qsTr("Keyboard shortcuts"); font.pixelSize: win.unit+12; font.bold: true; Layout.fillWidth: true }
                Btn { tip: qsTr("Close"); symbol: "close"; flat: true; onClicked: help.close() }
            }
            Rule {}
            Repeater {
                model: [
                    ["Ctrl+L", qsTr("Focus source URL")],
                    ["Enter", qsTr("Fetch from the URL field")],
                    ["Ctrl+S", qsTr("Download certificate")],
                    ["Ctrl+B", qsTr("Select or clear all profiles")],
                    ["Ctrl+Enter", qsTr("Review installation")],
                    ["Ctrl+1 / Ctrl+2", qsTr("Install / Dashboard")],
                    ["Ctrl+R", qsTr("Refresh browsers and records")],
                    ["F1 / Ctrl+?", qsTr("Keyboard shortcuts")],
                    ["Esc", qsTr("Dismiss dialog")],
                    ["Ctrl+W / Ctrl+Q", qsTr("Quit")]
                ]
                delegate: RowLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 20
                    Txt { text: modelData[0]; font.family: "monospace"; font.pixelSize: win.unit+2; color: win.accent; Layout.preferredWidth: (win.unit+2)*10 }
                    Txt { text: modelData[1]; Layout.fillWidth: true }
                }
            }
        }
    }
}
