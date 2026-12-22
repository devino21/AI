import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    visible: true
    width: 1060
    height: 780
    minimumWidth: 746
    minimumHeight: 560
    title: "OmaBasalt"
    font.family: "Adwaita Sans"
    color: theme.background
    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground
    readonly property bool rtl: Qt.application.layoutDirection === Qt.RightToLeft
    readonly property color ink: theme.light ? theme.foreground : Qt.tint(theme.foreground, "#98ffffff")
    readonly property color subtle: Qt.tint(theme.background, Qt.alpha(theme.foreground, 0.83))
    readonly property color sheet: Qt.tint(theme.background, Qt.alpha(theme.foreground, 0.052))
    readonly property color edge: Qt.tint(theme.background, Qt.alpha(theme.foreground, 0.19))
    readonly property color shade: Qt.tint(theme.background, theme.light ? "#0e000000" : "#40000000")
    readonly property color good: theme.colors.green
    readonly property color purple: theme.colors.magenta
    readonly property color accent: theme.accent
    readonly property color bad: theme.colors.red
    readonly property int base: backend.textSize
    readonly property int gap: width < 900 ? 15 : 24
    readonly property int fieldWidth: 204
    readonly property var info: backend.stats
    readonly property var draft: backend.options
    readonly property var current: info.config || draft
    readonly property bool live: ["active", "activating", "deactivating"].includes(info.state)
    // Whether dictation moves to the cloud in this session, or in the next one while stopped.
    readonly property bool offload: info.offload ?? draft["superwhisper-offload"] ?? true
    readonly property bool ready: live && !!info.ready && !busy
    readonly property bool busy: !!backend.action || info.state === "deactivating"
    readonly property int port: (live ? info.port : 0) || draft.port
    readonly property string url: "http://127.0.0.1:" + port
    readonly property string phase: backend.action === "restart" ? qsTr("Restarting") : backend.action === "stop" || info.state === "deactivating" ? qsTr("Stopping") : backend.action === "start" ? qsTr("Starting") : ready ? qsTr("Running") : live ? (info.percent ? qsTr("Loading %1%").arg(info.percent) : qsTr("Starting")) : info.state === "failed" ? qsTr("Failed") : info.state ? qsTr("Stopped") : qsTr("Checking")
    readonly property color signalColor: ready ? good : live || busy ? theme.colors.yellow : info.state === "failed" ? bad : subtle
    readonly property var activity: backend.activity
    readonly property var requests: activity.requests || []
    readonly property var clients: activity.clients || []
    readonly property bool generating: ready && clients.length > 0
    readonly property var lastRequest: requests[0] || ({})
    readonly property string lanUrl: info.lan ? "http://" + info.lan + ":" + port + "/v1" : ""
    readonly property string idleLabel: !ready ? qsTr("Offline") : !activity.clients ? qsTr("Connecting") : qsTr("Waiting for requests")
    readonly property var liveRate: ready && activity.clients ? (generating ? activity.rate || 0 : 0) : null
    function sourceLabel(c: var): string {
        const ip = c.peer || "";
        const name = backend.hostNames[ip] || "";
        const app = c.source !== ip ? c.source : "";
        const label = [name, app].filter(Boolean).join(" · ");
        return label && ip ? label + "  ·  " + ip : label || ip || "—";
    }
    readonly property string clientName: generating ? clients.map(c => sourceLabel(c)).join(", ") : requests.length ? sourceLabel(lastRequest) : idleLabel
    function tokens(rate: var): string {
        return typeof rate === "number" ? format(rate, 1) : "—";
    }
    property bool configuring: false
    property int section: 0
    property bool bigLog: false
    property bool follow: true
    property bool quitAfter: false
    property bool allowExit: false
    property string toastText
    function toast(t: string) {
        toastText = t;
        fade.restart();
    }
    readonly property bool canStart: !!info.installed && info.runtimeReady !== false
    readonly property var unusedVersions: info.unused || []
    function mainAction() {
        if (!busy && info.state && (live || canStart))
            backend.run(live ? "stop" : "start");
    }
    function leaveSettings() {
        if (backend.dirty)
            discard.open();
        else
            configuring = false;
    }
    function save(relaunch: bool) {
        if (!backend.save())
            return;
        configuring = false;
        if (relaunch)
            backend.run("restart");
        else
            toast(qsTr("Settings saved"));
    }
    function format(n: real, d: int): string {
        const lang = translator.language;
        return n.toLocaleString(Qt.locale(), "f", d);
    }
    function memory(mib: real): string {
        return mib < 1024 ? format(mib, 0) + " MiB" : format(mib / 1024, 1) + " GiB";
    }
    function copy(s: string) {
        backend.copy(s);
        toast(qsTr("Copied to clipboard"));
    }
    onActiveChanged: backend.monitor(active)
    Component.onCompleted: backend.monitor(active)
    onClosing: function (close) {
        if (allowExit)
            return;
        if (busy) {
            close.accepted = false;
            toast(qsTr("Wait for the service command to finish."));
            return;
        }
        if (backend.dirty || live) {
            close.accepted = false;
            exitBox.open();
        }
    }
    Timer {
        id: fade
        interval: 2200
        onTriggered: win.toastText = ""
    }
    Shortcut {
        sequence: "Ctrl+Q"
        onActivated: win.close()
    }
    Shortcut {
        sequence: "Ctrl+W"
        onActivated: win.close()
    }
    Shortcut {
        sequence: "F1"
        onActivated: help.visible ? help.close() : help.open()
    }
    Shortcut {
        sequence: "Ctrl+?"
        onActivated: help.visible ? help.close() : help.open()
    }
    Shortcut {
        sequence: "Ctrl+,"
        onActivated: win.configuring ? win.leaveSettings() : win.configuring = true
    }
    Shortcut {
        sequence: "Ctrl+1"
        onActivated: {
            win.configuring = true;
            win.section = 0;
        }
    }
    Shortcut {
        sequence: "Ctrl+2"
        onActivated: {
            win.configuring = true;
            win.section = 1;
        }
    }
    Shortcut {
        sequence: "Ctrl+3"
        onActivated: {
            win.configuring = true;
            win.section = 2;
        }
    }
    Shortcut {
        sequence: "Ctrl+4"
        onActivated: {
            win.configuring = true;
            win.section = 3;
        }
    }
    Shortcut {
        sequence: "Ctrl+S"
        enabled: win.configuring
        onActivated: if (backend.dirty)
            win.save(false)
    }
    Shortcut {
        sequence: "Ctrl+Z"
        enabled: win.configuring
        onActivated: backend.undo()
    }
    Shortcut {
        sequence: "Ctrl+Shift+Z"
        enabled: win.configuring
        onActivated: backend.redo()
    }
    Shortcut {
        sequence: "Ctrl+Return"
        enabled: !win.configuring
        onActivated: win.mainAction()
    }
    Shortcut {
        sequence: "Ctrl+R"
        enabled: win.live && !win.busy && !win.configuring
        onActivated: backend.run("restart")
    }
    Shortcut {
        sequence: "Ctrl+O"
        enabled: win.ready
        onActivated: backend.browse(true)
    }
    Shortcut {
        sequence: "Ctrl+F"
        enabled: !win.configuring
        onActivated: {
            search.forceActiveFocus();
            search.selectAll();
        }
    }
    Shortcut {
        sequence: "Ctrl+L"
        enabled: !win.configuring
        onActivated: win.bigLog = !win.bigLog
    }
    Shortcut {
        sequence: "Ctrl+G"
        onActivated: vramBox.open()
    }
    Shortcut {
        sequence: "Ctrl+M"
        enabled: !exitBox.visible && !help.visible && !discard.visible && !cleanBox.visible
        onActivated: historyBox.visible ? historyBox.close() : historyBox.open()
    }
    Shortcut {
        sequence: "Escape"
        enabled: !exitBox.visible && !help.visible && !discard.visible && !cleanBox.visible && !historyBox.visible
        onActivated: {
            if (win.configuring)
                win.leaveSettings();
            else if (search.text)
                search.clear();
            else
                win.bigLog = false;
        }
    }

    component Txt: Label {
        color: win.ink
        font.pixelSize: win.base + 2
        textFormat: Text.PlainText
        elide: Text.ElideRight
        verticalAlignment: Text.AlignVCenter
    }
    component Small: Txt {
        color: win.subtle
        font.pixelSize: win.base + 1
    }
    component Mono: Small {
        font.family: "Adwaita Mono"
        font.pixelSize: win.base
    }
    component SymbolText: Txt {
        font.family: "Font Awesome 7 Free Solid"
        font.weight: Font.Black
        font.pixelSize: win.base + 2
    }
    component Rule: Rectangle {
        Layout.fillWidth: true
        implicitHeight: 1
        color: win.edge
    }
    component Surface: Rectangle {
        color: win.sheet
        radius: theme.radius
        border.color: win.edge
    }
    component Btn: AbstractButton {
        id: btn
        property string glyph
        property string hint
        property bool solid: false
        property bool ghost: false
        property color tone: win.accent
        property bool selected: false
        property int h: 36
        property color caption: solid ? theme.accentForeground : selected ? tone : win.ink
        Accessible.name: text || hint
        implicitWidth: Math.max(h, labelRow.implicitWidth + (text ? 26 : 12))
        implicitHeight: h
        opacity: enabled ? 1 : 0.40
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus
        ToolTip.visible: hovered && hint.length > 0
        ToolTip.delay: 450
        ToolTip.text: hint
        background: Rectangle {
            radius: Math.min(6, theme.radius)
            color: btn.solid ? Qt.tint(btn.tone, btn.down ? "#26000000" : btn.hovered ? "#22ffffff" : "transparent") : Qt.alpha(btn.selected ? btn.tone : win.ink, btn.down ? 0.19 : btn.hovered ? 0.12 : btn.selected ? 0.10 : btn.ghost ? 0 : 0.04)
            border.color: btn.visualFocus ? win.accent : btn.ghost || btn.solid ? "transparent" : btn.selected ? Qt.alpha(btn.tone, .46) : win.edge
            border.width: btn.visualFocus ? 2 : 1
            Behavior on color {
                ColorAnimation {
                    duration: 100
                }
            }
        }
        contentItem: Item {
            Row {
                id: labelRow
                anchors.centerIn: parent
                spacing: 9
                SymbolText {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: !!btn.glyph
                    text: btn.glyph
                    color: btn.caption
                    font.pixelSize: win.base + 1
                }
                Txt {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: !!btn.text
                    text: btn.text
                    color: btn.caption
                    font.weight: Font.DemiBold
                }
            }
        }
        HoverHandler {
            cursorShape: Qt.PointingHandCursor
        }
    }
    component RuntimePanel: ColumnLayout {
        id: panel
        spacing: 0
        readonly property bool stopped: ["inactive", "failed"].includes(win.info.state) && !win.busy
        property string picked: ""
        readonly property var versions: win.info.versions || []
        readonly property string choice: versions.includes(picked) ? picked : versions[0] || ""
        readonly property bool current: choice === win.info.runtime && !!win.info.runtimeReady
        readonly property bool local: (win.info.runtimes || []).includes(choice)
        readonly property bool blocked: !local && (win.info.blocked || []).includes(choice)
        Connections {
            target: backend
            function onCompleted(command: string, ok: bool) {
                if (ok && command === "runtime-check")
                    panel.picked = "";
                if (ok && command === "runtime-rollback")
                    panel.picked = win.info.previous || "";
            }
        }
        RowLayout {
            Layout.margins: 20
            spacing: 12
            ColumnLayout {
                Layout.fillWidth: true
                Txt {
                    text: "Basalt  " + (win.info.runtimeReady ? "v" + win.info.runtime : qsTr("Not installed"))
                    font.bold: true
                    font.pixelSize: win.base + 5
                }
                Small {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: win.info.target ? qsTr("Latest stable at last check: v%1").arg(win.info.target) :
                          qsTr("Check GitHub to find stable releases.")
                }
            }
            Btn {
                text: qsTr("Check GitHub")
                objectName: "checkRuntime"
                enabled: !win.busy
                onClicked: backend.run("runtime-check")
            }
        }
        RowLayout {
            visible: !!panel.choice
            Layout.leftMargin: 20
            Layout.rightMargin: 20
            Layout.bottomMargin: 16
            spacing: 12
            ComboBox {
                id: releaseBox
                objectName: "runtimeVersion"
                Accessible.name: qsTr("Basalt version")
                Layout.preferredWidth: 162
                Layout.preferredHeight: 38
                enabled: !win.busy
                model: panel.versions
                currentIndex: panel.versions.indexOf(panel.choice)
                onActivated: i => panel.picked = panel.versions[i]
                font.pixelSize: win.base + 2
                Material.roundedScale: theme.radius
                background: Rectangle {
                    color: win.shade
                    radius: Math.min(4, theme.radius)
                    border.color: releaseBox.activeFocus ? win.accent : win.edge
                }
                contentItem: Txt {
                    leftPadding: 12
                    rightPadding: 30
                    text: releaseBox.displayText
                }
            }
            Btn {
                objectName: "releaseNotes"
                text: qsTr("Release notes")
                ghost: true
                selected: true
                onClicked: Qt.openUrlExternally("https://github.com/jesdga95/basalt/releases/tag/v" + panel.choice)
            }
            Item { Layout.fillWidth: true }
            Btn {
                objectName: "upgradeRuntime"
                text: panel.current ? (panel.choice === win.info.target ? qsTr("Up to date") : qsTr("Selected")) :
                      panel.blocked ? qsTr("Unavailable") : panel.local ? qsTr("Use %1").arg(panel.choice) :
                      qsTr("Install %1").arg(panel.choice)
                solid: !panel.current && !panel.blocked
                enabled: panel.stopped && !!panel.choice && !panel.current && !panel.blocked
                onClicked: backend.run("runtime-install " + panel.choice)
            }
        }
        Small {
            visible: panel.blocked
            Layout.fillWidth: true
            Layout.leftMargin: 20
            Layout.rightMargin: 20
            Layout.bottomMargin: 16
            wrapMode: Text.Wrap
            text: qsTr("This release needs a Linux x64 archive and Basalt's signature.")
        }
        RowLayout {
            visible: !!win.info.runtimeReady || !!win.info.previous
            Layout.leftMargin: 20
            Layout.rightMargin: 20
            Layout.bottomMargin: 16
            spacing: 12
            Small {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: win.unusedVersions.length ? qsTr("Also installed: %1").arg(win.unusedVersions.join(", ")) :
                      qsTr("No other versions installed")
            }
            Btn {
                objectName: "cleanRuntimes"
                text: qsTr("Clean up")
                hint: qsTr("Delete every version except the one in use.")
                enabled: !!win.info.runtimeReady && win.unusedVersions.length > 0 && !win.busy
                onClicked: cleanBox.open()
            }
            Btn {
                objectName: "rollbackRuntime"
                visible: !!win.info.previous
                text: qsTr("Roll back to %1").arg(win.info.previous || "…")
                enabled: panel.stopped
                onClicked: backend.run("runtime-rollback")
            }
        }
        Rule {}
        Txt {
            Layout.leftMargin: 20
            Layout.topMargin: 16
            text: qsTr("Model for the next session")
            font.bold: true
            font.pixelSize: win.base + 4
        }
        Repeater {
            model: ["sc117", "obliteratus"]
            delegate: RowLayout {
                required property string modelData
                Layout.fillWidth: true
                readonly property bool activePack: win.info.pack === modelData
                readonly property bool present: (win.info.packs || []).includes(modelData)
                Layout.leftMargin: 20
                Layout.rightMargin: 20
                Layout.preferredHeight: 68
                spacing: 12
                Rectangle {
                    color: activePack && present ? win.good : win.edge
                    implicitWidth: 8
                    implicitHeight: 8
                    radius: 4
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Txt {
                        text: modelData === "sc117" ? "SC117   ·   Qwen4-35B-A3B" : "OBLITERATUS   ·   Qwen4-35B-A3B"
                        font.weight: Font.DemiBold
                    }
                    Mono {
                        text: "NVFP4   /   34.4 GB   /   " + (present ? qsTr("Installed") : qsTr("Not installed"))
                    }
                }
                Btn {
                    objectName: "pack-" + modelData
                    Layout.minimumWidth: 114
                    text: !present ? qsTr("Copy download command") : activePack ? qsTr("Selected") : qsTr("Use model")
                    selected: activePack && present
                    enabled: !present || (stopped && !activePack)
                    onClicked: present ? backend.run("use-" + modelData) : win.copy("omabasalt-server download " + modelData)
                }
            }
        }
        Rule {}
        Small {
            Layout.fillWidth: true
            Layout.margins: 20
            wrapMode: Text.Wrap
            color: backend.componentMessage ? win.accent : win.subtle
            text: backend.componentMessage || (win.live ? qsTr("Stop the server before switching models or runtimes.") :
                  qsTr("Install verifies the archive and checks the GPU before switching. Your existing runtime stays available."))
        }
    }
    component Badge: Rectangle {
        implicitWidth: statusRow.implicitWidth + 20
        implicitHeight: 26
        color: Qt.alpha(win.signalColor, .105)
        radius: Math.min(4, theme.radius)
        Row {
            id: statusRow
            anchors.centerIn: parent
            spacing: 7
            Rectangle {
                width: 7
                height: 7
                radius: 4
                color: win.signalColor
                anchors.verticalCenter: parent.verticalCenter
            }
            Txt {
                text: win.phase
                color: win.signalColor
                font.pixelSize: win.base
                font.weight: Font.DemiBold
            }
        }
    }

    // Draw the ridges from back to front so every line follows the same terrain.
    component Terrain: Canvas {
        property color baseColor: win.sheet
        property color sky: win.accent
        property color glow: win.purple
        onBaseColorChanged: requestPaint()
        onSkyChanged: requestPaint()
        onGlowChanged: requestPaint()
        onPaint: {
            let c = getContext("2d"), w = width, h = height;
            if (w <= 0 || h <= 0)
                return;
            c.reset();
            const g = c.createRadialGradient(w * .63, h * .42, 1, w * .63, h * .42, w * .39);
            g.addColorStop(0, Qt.alpha(glow, .19));
            g.addColorStop(1, Qt.alpha(glow, 0));
            c.fillStyle = g;
            c.fillRect(0, 0, w, h);
            c.fillStyle = Qt.alpha(sky, .22);
            for (let i = 1; i < w / 17; i++)
                for (let j = 1; j < h / 17; j++)
                    c.fillRect(i * 17, j * 17, 1.2, 1.2);
            function bell(x, m, s) {
                return Math.exp(-((x - m) * (x - m)) / (s * s));
            }
            for (let i = 0; i < 42; i++) {
                const t = i / 41;
                c.beginPath();
                c.moveTo(-1, h + 2);
                for (let px = 0; px <= w + 3; px += 3) {
                    let x = px / w;
                    let m = (.52 - .25 * t) * bell(x, .65 + .13 * t, .105 + .048 * t) + .28 * bell(x, .39 + .18 * t, .114) + .32 * bell(x, 1 - .07 * t, .09 + .12 * t);
                    let y = .74 + t * .56 - m + .035 * Math.sin(21 * x + t * 6) + .015 * Math.cos(43 * x - t * 5) + .005 * Math.sin(140 * x + t * 5);
                    c.lineTo(px, y * h);
                }
                c.lineTo(w + 2, h + 2);
                c.closePath();
                c.fillStyle = baseColor;
                c.fill();
                const line = c.createLinearGradient(0, 0, w, 0);
                line.addColorStop(0, Qt.alpha(sky, 0));
                line.addColorStop(.38, Qt.alpha(sky, .35));
                line.addColorStop(.67, Qt.alpha(sky, .85 - t * .35));
                line.addColorStop(1, Qt.alpha(glow, .57));
                c.strokeStyle = line;
                c.lineWidth = 1.05;
                c.stroke();
            }
            const mask = c.createLinearGradient(0, 0, w, 0);
            mask.addColorStop(0, baseColor);
            mask.addColorStop(.38, Qt.alpha(baseColor, 0));
            c.fillStyle = mask;
            c.fillRect(0, 0, w, h);
        }
    }
    component Stat: Surface {
        id: stat
        required property string glyph
        required property string caption
        required property string primary
        property string extra
        property color tint: win.accent
        property real ratio: 0
        property string note
        property string more
        property string moreHint
        signal opened
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        Layout.fillHeight: true
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: win.width < 900 ? 12 : 16
            spacing: 6
            RowLayout {
                spacing: 9
                SymbolText {
                    color: stat.tint
                    text: stat.glyph
                }
                Small {
                    text: stat.caption
                    font.weight: Font.Medium
                    Layout.fillWidth: true
                }
            }
            RowLayout {
                spacing: 6
                Layout.fillHeight: true
                Txt {
                    text: stat.primary
                    font.pixelSize: win.base + 9
                    font.weight: Font.DemiBold
                    Layout.minimumWidth: 0
                }
                Small {
                    text: stat.extra
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignVCenter
                    Layout.topMargin: 4
                }
                Btn {
                    objectName: "more"
                    visible: !!stat.more
                    text: stat.more
                    hint: stat.moreHint
                    h: 28
                    onClicked: stat.opened()
                }
            }
            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 18
                Rectangle {
                    visible: !stat.note
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width
                    height: 5
                    radius: Math.min(2, theme.radius)
                    color: win.edge
                    Rectangle {
                        height: parent.height
                        width: parent.width * Math.min(1, stat.ratio)
                        color: stat.tint
                        radius: parent.radius
                        Behavior on width {
                            NumberAnimation {
                                duration: 240
                            }
                        }
                    }
                }
                Small {
                    visible: !!stat.note
                    anchors.fill: parent
                    text: stat.note
                    font.pixelSize: win.base
                }
            }
        }
    }

    ListModel {
        id: history
    }
    ListModel {
        id: shown
    }
    function filterLog() {
        shown.clear();
        for (let i = 0; i < history.count; ++i) {
            const entry = history.get(i);
            if (entry.message.toLowerCase().includes(search.text.toLowerCase()))
                shown.append({
                    stamp: entry.stamp,
                    message: entry.message
                });
        }
        if (follow)
            scrollSoon.restart();
    }
    function pushLog(stamp: string, msg: string) {
        const row = {
            stamp: stamp,
            message: msg
        };
        history.append(row);
        if (history.count > 1800) {
            history.remove(0, 300);
            filterLog();
            return;
        }
        if (msg.toLowerCase().includes(search.text.toLowerCase()))
            shown.append(row);
        if (follow && !scrollSoon.running)
            scrollSoon.start();
    }
    Timer {
        id: scrollSoon
        interval: 65
        onTriggered: if (win.follow)
            logView.positionViewAtEnd()
    }
    Connections {
        target: backend
        function onLine(time: string, message: string) {
            win.pushLog(time, message);
        }
        function onCompleted(command: string, ok: bool) {
            if (win.quitAfter) {
                win.quitAfter = false;
                if (ok) {
                    win.allowExit = true;
                    win.close();
                }
            }
        }
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rtl
        LayoutMirroring.childrenInherit: true
        ColumnLayout {
            anchors.fill: parent
            spacing: 0
            RowLayout {
                Layout.leftMargin: win.gap
                Layout.rightMargin: win.gap
                Layout.preferredHeight: 64
                spacing: 10
                Image {
                    source: "qrc:/omabasalt.svg"
                    sourceSize: Qt.size(64, 64)
                    Layout.preferredWidth: 34
                    Layout.preferredHeight: 34
                }
                Txt {
                    text: "OmaBasalt"
                    font.weight: Font.Bold
                    font.pixelSize: win.base + 11
                }
                Mono {
                    text: "v3.3   /   Basalt " + (win.info.runtimeReady ? win.info.runtime : "—")
                    visible: win.width > 810
                    Layout.topMargin: 5
                }
                Item {
                    Layout.fillWidth: true
                }
                Btn {
                    glyph: "\uf07b"
                    ghost: true
                    hint: qsTr("Open models folder")
                    onClicked: backend.browse(false)
                }
                Btn {
                    glyph: "\uf11c"
                    ghost: true
                    hint: qsTr("Keyboard shortcuts")
                    onClicked: help.open()
                }
                Btn {
                    objectName: "settings"
                    text: win.configuring ? qsTr("Overview") : qsTr("Settings")
                    glyph: win.configuring ? "\uf060" : "\uf1de"
                    selected: backend.dirty
                    onClicked: win.configuring ? win.leaveSettings() : win.configuring = true
                }
            }
            Rule {}
            Rectangle {
                visible: !!backend.error || win.info.installed === false || win.info.runtimeReady === false
                color: Qt.alpha(win.bad, .10)
                Layout.fillWidth: true
                implicitHeight: errors.implicitHeight + 14
                RowLayout {
                    id: errors
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.margins: win.gap
                    anchors.verticalCenter: parent.verticalCenter
                    SymbolText {
                        text: "\uf071"
                        color: win.bad
                    }
                    Txt {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        maximumLineCount: 3
                        text: backend.error || (win.info.runtimeReady === false ? qsTr("Install Basalt under Settings → Runtime.") : qsTr("Model missing or incomplete. Run %1.").arg("omabasalt-server download " + win.info.pack))
                    }
                    Btn {
                        glyph: "\uf00d"
                        hint: qsTr("Dismiss")
                        visible: !!backend.error
                        ghost: true
                        onClicked: backend.dismiss()
                    }
                }
            }
            StackLayout {
                currentIndex: win.configuring ? 1 : 0
                Layout.fillHeight: true
                Layout.fillWidth: true
                Item {
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: win.gap
                        anchors.topMargin: win.height < 680 ? 10 : win.gap - 4
                        anchors.bottomMargin: anchors.topMargin
                        spacing: win.height < 680 ? 10 : 16
                        Surface {
                            visible: !win.bigLog
                            Layout.fillWidth: true
                            Layout.preferredHeight: win.height < 680 ? 162 : 188
                            clip: true
                            Terrain {
                                id: terrain
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.bottom: parent.bottom
                                anchors.margins: 1
                                width: Math.min(parent.width * .62, parent.width - 340)
                                transform: Scale {
                                    xScale: win.rtl ? -1 : 1
                                    origin.x: terrain.width / 2
                                }
                            }
                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: win.height < 680 ? 14 : 22
                                spacing: 6
                                RowLayout {
                                    spacing: 12
                                    Badge {}
                                    Mono {
                                        text: win.live && win.info.since ? qsTr("Uptime %1").arg(new Date(Math.max(0, win.info.now - win.info.since) * 1000).toISOString().slice(11, 19)) : qsTr("Local server")
                                    }
                                }
                                Txt {
                                    text: "Qwen4-35B-A3B"
                                    font.pixelSize: win.base + (win.height < 680 ? 14 : 18)
                                    font.weight: Font.Bold
                                    font.letterSpacing: -.6
                                }
                                Mono {
                                    text: (win.info.pack === "obliteratus" ? "OBLITERATUS" : "SC117") + "   /   NVFP4   /   34.4 GB   /   " + win.format(win.current["max-context"] || 65536, 0) + " ctx"
                                    color: win.subtle
                                    Layout.fillWidth: true
                                }
                                Item {
                                    Layout.fillHeight: true
                                }
                                RowLayout {
                                    spacing: 10
                                    Btn {
                                        objectName: "power"
                                        solid: !win.live
                                        selected: win.live
                                        tone: win.live ? win.bad : win.accent
                                        h: 40
                                        text: win.live ? qsTr("Stop server") : qsTr("Start server")
                                        glyph: win.live ? "\uf04d" : "\uf04b"
                                        enabled: !win.busy && !!win.info.state && (win.live || win.canStart)
                                        onClicked: win.mainAction()
                                    }
                                    Btn {
                                        objectName: "restart"
                                        text: qsTr("Restart")
                                        glyph: "\uf2f9"
                                        h: 40
                                        enabled: win.live && !win.busy
                                        onClicked: backend.run("restart")
                                    }
                                    Btn {
                                        objectName: "chat"
                                        text: qsTr("Open chat")
                                        glyph: "\uf08e"
                                        h: 40
                                        enabled: win.ready
                                        solid: win.ready
                                        onClicked: backend.browse(true)
                                    }
                                }
                            }
                            Rectangle {
                                visible: win.live && !win.ready
                                anchors.bottom: parent.bottom
                                anchors.bottomMargin: 1
                                height: 3
                                width: parent.width * (win.info.percent || 0) / 100
                                color: win.accent
                                Behavior on width {
                                    NumberAnimation {
                                        duration: 220
                                    }
                                }
                            }
                        }
                        RowLayout {
                            visible: !win.bigLog
                            Layout.preferredHeight: win.height < 680 ? 92 : 112
                            Layout.fillHeight: false
                            Layout.maximumHeight: win.height < 680 ? 92 : 112
                            spacing: 12
                            Stat {
                                objectName: "gpuCard"
                                more: qsTr("Free up")
                                moreHint: qsTr("What uses GPU memory")
                                onOpened: vramBox.open()
                                glyph: "\uf2db"
                                caption: win.info.card || qsTr("GPU memory")
                                primary: win.info.vramTotal ? win.format(win.info.vram, 1) : "—"
                                extra: win.info.vramTotal ? "/ " + win.format(win.info.vramTotal, 1) + " GiB" : ""
                                ratio: win.info.vramTotal ? win.info.vram / win.info.vramTotal : 0
                                note: win.info.vramTotal ? "" : qsTr("No GPU data")
                            }
                            Stat {
                                glyph: "\uf538"
                                caption: qsTr("System memory")
                                tint: win.purple
                                primary: win.info.ramTotal ? win.format(win.info.ram, 1) : "—"
                                extra: win.info.ramTotal ? "/ " + win.format(win.info.ramTotal, 1) + " GiB" : ""
                                ratio: win.info.ramTotal ? win.info.ram / win.info.ramTotal : 0
                            }
                            Stat {
                                objectName: "dictation"
                                glyph: "\uf130"
                                caption: "Superwhisper"
                                tint: win.info.sw === "cloud" ? win.accent : win.good
                                primary: win.info.sw === "cloud" ? qsTr("Cloud") : win.info.sw === "offline" ? qsTr("Offline") : win.info.sw === "offline_lite" ? qsTr("Offline Lite") : win.info.sw === "off" ? qsTr("Off") : "—"
                                note: win.info.sw === "cloud" ? qsTr("Dictation uses the internet") : win.offload ? qsTr("Uses Cloud while running") : qsTr("Unchanged while running")
                            }
                        }
                        Surface {
                            visible: !win.bigLog
                            Layout.fillWidth: true
                            Layout.preferredHeight: win.height < 680 ? 62 : 78
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 16
                                anchors.rightMargin: 16
                                spacing: win.width < 900 ? 12 : 20
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: win.width * .32
                                    spacing: 3
                                    RowLayout {
                                        Layout.fillWidth: true
                                        Small {
                                            Layout.fillWidth: true
                                            text: qsTr("Live generation")
                                        }
                                        Txt {
                                            objectName: "tokenRate"
                                            text: win.tokens(win.liveRate)
                                            color: win.generating ? win.good : win.ink
                                            font.pixelSize: win.base + 6
                                            font.weight: Font.DemiBold
                                        }
                                        Mono { text: "tok/s" }
                                    }
                                    Canvas {
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: win.height < 680 ? 20 : 30
                                        property var samples: (win.activity.series || []).slice(-59).concat([win.liveRate || 0])
                                        property color tone: win.generating ? win.good : win.accent
                                        onToneChanged: requestPaint()
                                        onSamplesChanged: requestPaint()
                                        onPaint: {
                                            const ctx = getContext("2d");
                                            ctx.reset();
                                            const baseY = height - 3, step = (width - 4) / 59;
                                            ctx.fillStyle = Qt.alpha(tone, .22);
                                            for (let j = 0; j <= 4; ++j)
                                                ctx.fillRect(j * (width - 1) / 4, 0, 1, height);
                                            ctx.fillRect(0, baseY, width, 1);
                                            const peak = Math.max(1, ...samples);
                                            ctx.beginPath();
                                            ctx.moveTo(0, baseY);
                                            for (let i = 0; i < samples.length; ++i)
                                                ctx.lineTo((60 - samples.length + i) * step, baseY - (samples[i] || 0) / peak * (baseY - 3));
                                            ctx.strokeStyle = tone;
                                            ctx.lineWidth = 1.7;
                                            ctx.stroke();
                                            ctx.lineTo(width, baseY);
                                            ctx.fillStyle = Qt.alpha(tone, .18);
                                            ctx.fill();
                                            if (win.liveRate !== null) {
                                                ctx.beginPath();
                                                ctx.arc(width - 4, baseY - win.liveRate / peak * (baseY - 3), 3, 0, 2 * Math.PI);
                                                ctx.fillStyle = tone;
                                                ctx.fill();
                                            }
                                        }
                                        HoverHandler { id: overChart }
                                        ToolTip.visible: overChart.hovered
                                        ToolTip.text: qsTr("Generated tokens per second · last 60 seconds")
                                    }
                                }
                                Rectangle { color: win.edge; implicitWidth: 1; implicitHeight: 38 }
                                ColumnLayout {
                                    spacing: 4
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: win.width * .33
                                    Small {
                                        text: win.generating ? qsTr("Active source") : win.requests.length ? qsTr("Last source") : qsTr("Source")
                                    }
                                    Txt {
                                        objectName: "clientName"
                                        Layout.fillWidth: true
                                        text: win.clientName
                                        HoverHandler { id: overSource }
                                        ToolTip.visible: overSource.hovered
                                        ToolTip.text: win.clientName
                                        font.weight: Font.DemiBold
                                        font.pixelSize: win.base + 4
                                    }
                                }
                                ColumnLayout {
                                    spacing: 4
                                    visible: win.width > 890
                                    Small { text: qsTr("Active / queued") }
                                    Mono {
                                        text: win.clients.length + " / " + (win.activity.queued || 0)
                                        color: win.ink
                                        font.pixelSize: win.base + 3
                                    }
                                }
                                Btn {
                                    text: qsTr("History")
                                    glyph: "\uf1da"
                                    hint: qsTr("Request history") + "  ·  Ctrl+M"
                                    onClicked: historyBox.open()
                                }
                            }
                        }
                        Surface {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.minimumHeight: 100
                            color: win.shade
                            ColumnLayout {
                                anchors.fill: parent
                                spacing: 0
                                RowLayout {
                                    Layout.leftMargin: 16
                                    Layout.rightMargin: 10
                                    Layout.preferredHeight: 52
                                    spacing: 6
                                    SymbolText {
                                        text: "\uf120"
                                        color: win.accent
                                        Layout.rightMargin: 4
                                    }
                                    Txt {
                                        text: qsTr("Service log")
                                        font.weight: Font.DemiBold
                                        font.pixelSize: win.base + 3
                                    }
                                    Item {
                                        Layout.fillWidth: true
                                    }
                                    Rectangle {
                                        color: win.sheet
                                        radius: Math.min(theme.radius, 4)
                                        border.color: search.activeFocus ? win.accent : win.edge
                                        implicitHeight: 31
                                        Layout.preferredWidth: win.width < 860 ? 124 : 188
                                        SymbolText {
                                            anchors.left: parent.left
                                            anchors.leftMargin: 10
                                            anchors.verticalCenter: parent.verticalCenter
                                            text: "\uf002"
                                            font.pixelSize: win.base
                                            color: win.subtle
                                        }
                                        TextField {
                                            id: search
                                            objectName: "search"
                                            anchors.fill: parent
                                            anchors.leftMargin: 30
                                            anchors.rightMargin: 4
                                            placeholderText: qsTr("Filter log")
                                            background: Item {}
                                            padding: 0
                                            topPadding: 0
                                            bottomPadding: 0
                                            font.pixelSize: win.base + 1
                                            verticalAlignment: TextInput.AlignVCenter
                                            onTextChanged: win.filterLog()
                                        }
                                    }
                                    Btn {
                                        objectName: "follow"
                                        text: qsTr("Follow")
                                        glyph: "\uf063"
                                        selected: win.follow
                                        h: 31
                                        onClicked: {
                                            win.follow = !win.follow;
                                            if (win.follow)
                                                logView.positionViewAtEnd();
                                        }
                                    }
                                    Btn {
                                        glyph: "\uf0c5"
                                        hint: qsTr("Copy visible log")
                                        h: 30
                                        ghost: true
                                        enabled: shown.count > 0
                                        onClicked: {
                                            let lines = [];
                                            for (let i = 0; i < shown.count; i++) {
                                                let entry = shown.get(i);
                                                lines.push(entry.stamp + "  " + entry.message);
                                            }
                                            win.copy(lines.join("\n"));
                                        }
                                    }
                                    Btn {
                                        glyph: "\uf2ed"
                                        hint: qsTr("Clear view")
                                        h: 30
                                        ghost: true
                                        enabled: history.count > 0
                                        onClicked: {
                                            history.clear();
                                            shown.clear();
                                        }
                                    }
                                    Btn {
                                        glyph: win.bigLog ? "\uf066" : "\uf065"
                                        hint: qsTr("Toggle full log")
                                        h: 30
                                        ghost: true
                                        onClicked: win.bigLog = !win.bigLog
                                    }
                                }
                                Rule {}
                                Item {
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    ListView {
                                        id: logView
                                        objectName: "log"
                                        anchors.fill: parent
                                        anchors.margins: 8
                                        anchors.leftMargin: 16
                                        clip: true
                                        model: shown
                                        spacing: 4
                                        LayoutMirroring.enabled: false
                                        LayoutMirroring.childrenInherit: true
                                        boundsBehavior: Flickable.StopAtBounds
                                        reuseItems: true
                                        ScrollBar.vertical: ScrollBar {
                                            id: bar
                                            policy: ScrollBar.AlwaysOn
                                            onPressedChanged: if (pressed)
                                                win.follow = false
                                        }
                                        onMovementStarted: win.follow = false
                                        onHeightChanged: if (win.follow)
                                            scrollSoon.restart()
                                        onContentYChanged: if ((dragging || flicking || bar.pressed) && !atYEnd)
                                            win.follow = false
                                        WheelHandler {
                                            target: null
                                            blocking: false
                                            onWheel: event => {
                                                if (event.angleDelta.y > 0)
                                                    win.follow = false;
                                                event.accepted = false;
                                            }
                                        }
                                        delegate: RowLayout {
                                            required property string stamp
                                            required property string message
                                            width: logView.width - 18
                                            spacing: 14
                                            Mono {
                                                Layout.alignment: Qt.AlignTop
                                                Layout.preferredWidth: win.base * 5.5
                                                text: parent.stamp
                                                color: Qt.alpha(win.subtle, .8)
                                            }
                                            TextEdit {
                                                Layout.fillWidth: true
                                                readOnly: true
                                                selectByMouse: true
                                                font.family: "Adwaita Mono"
                                                font.pixelSize: win.base + 1
                                                wrapMode: TextEdit.Wrap
                                                textFormat: TextEdit.PlainText
                                                text: parent.message
                                                color: /error|failed|cannot/i.test(text) ? win.bad : /warning/i.test(text) ? theme.colors.yellow : /ready|loaded, ctx|^\$|Superwhisper/i.test(text) ? win.good : /stopped|Starting|Started|^[$]/i.test(text) ? win.accent : theme.foreground
                                            }
                                        }
                                    }
                                    Small {
                                        anchors.centerIn: parent
                                        visible: !shown.count
                                        text: search.text ? qsTr("No matching lines") : qsTr("Start the server to see its output here.")
                                    }
                                }
                            }
                        }
                    }
                }
                Item {
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: win.gap
                        spacing: 14
                        RowLayout {
                            Txt {
                                text: qsTr("Settings")
                                font.pixelSize: win.base + 11
                                font.weight: Font.Bold
                            }
                            Item {
                                Layout.fillWidth: true
                            }
                            Btn {
                                hint: qsTr("Undo")
                                glyph: "\uf2ea"
                                ghost: true
                                enabled: backend.undoable
                                onClicked: backend.undo()
                            }
                            Btn {
                                hint: qsTr("Redo")
                                glyph: "\uf2f9"
                                ghost: true
                                enabled: backend.redoable
                                onClicked: backend.redo()
                            }
                            Btn {
                                visible: win.section !== 3
                                text: qsTr("Reset defaults")
                                onClicked: backend.reset(true)
                            }
                        }
                        RowLayout {
                            spacing: 8
                            Repeater {
                                model: [qsTr("Engine"), qsTr("Sampling"), qsTr("Service"), qsTr("Runtime")]
                                delegate: Btn {
                                    required property int index
                                    required property string modelData
                                    glyph: ["\uf2db", "\uf1de", "\uf233", "\uf019"][index]
                                    text: modelData
                                    selected: win.section === index
                                    onClicked: win.section = index
                                }
                            }
                            Item {
                                Layout.fillWidth: true
                            }
                            Badge {}
                        }
                        Surface {
                            Layout.fillHeight: true
                            Layout.fillWidth: true
                            ScrollView {
                                id: opts
                                anchors.fill: parent
                                anchors.margins: 1
                                clip: true
                                contentWidth: availableWidth
                                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                                Column {
                                    width: opts.availableWidth
                                    Repeater {
                                        model: win.groups[win.section] || []
                                        delegate: SettingRow {
                                            required property var modelData
                                            width: opts.availableWidth
                                            entry: modelData
                                        }
                                    }
                                    RuntimePanel {
                                        visible: win.section === 3
                                        width: parent.width
                                    }
                                    RowLayout {
                                        visible: win.section === 2
                                        width: parent.width
                                        height: 88
                                        ColumnLayout {
                                            Layout.leftMargin: 20
                                            Layout.fillWidth: true
                                            Txt {
                                                text: qsTr("Restore dictation")
                                                font.weight: Font.DemiBold
                                            }
                                            Small {
                                                Layout.fillWidth: true
                                                text: qsTr("Retry a pending restoration after a failed shutdown.")
                                                wrapMode: Text.Wrap
                                            }
                                        }
                                        Btn {
                                            text: qsTr("Retry restore")
                                            enabled: !win.live && !win.busy && !!win.info.recovery
                                            onClicked: backend.run("restore")
                                            Layout.rightMargin: 20
                                        }
                                    }
                                }
                            }
                        }
                        RowLayout {
                            spacing: 10
                            Small {
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                text: win.section === 3 ? qsTr("Runtime and model choices apply immediately.") : win.live ? qsTr("Restart to apply saved changes.") : qsTr("Saved settings apply on the next start.")
                            }
                            Btn {
                                text: win.section === 3 ? qsTr("Overview") : qsTr("Cancel")
                                onClicked: win.leaveSettings()
                            }
                            Btn {
                                objectName: "save"
                                visible: win.section !== 3
                                text: qsTr("Save")
                                solid: !win.live
                                enabled: backend.dirty
                                onClicked: win.save(false)
                            }
                            Btn {
                                text: qsTr("Save & restart")
                                visible: win.live && win.section !== 3
                                solid: true
                                enabled: !win.busy && (backend.dirty || backend.pending)
                                onClicked: win.save(true)
                            }
                        }
                    }
                }
            }
            Rule {}
            RowLayout {
                Layout.leftMargin: win.gap - 6
                Layout.rightMargin: win.gap
                Layout.preferredHeight: 40
                spacing: 12
                Btn {
                    glyph: "\uf0c5"
                    hint: qsTr("Copy API address")
                    text: win.url + "/v1"
                    ghost: true
                    h: 30
                    caption: win.subtle
                    onClicked: win.copy(win.url + "/v1")
                }
                Btn {
                    visible: !!win.lanUrl && (!win.toastText && !backend.pending && !backend.dirty)
                    glyph: "\uf6ff"
                    hint: qsTr("Copy LAN API address")
                    text: win.lanUrl
                    ghost: true
                    h: 30
                    caption: win.accent
                    onClicked: win.copy(win.lanUrl)
                }
                Btn {
                    objectName: "copyKey"
                    visible: !!backend.clientKey
                    glyph: "\uf084"
                    hint: qsTr("Copy API key")
                    ghost: true
                    h: 30
                    caption: win.accent
                    onClicked: win.copy(backend.clientKey)
                }
                Item {
                    Layout.fillWidth: true
                }
                Small {
                    visible: !!win.toastText || backend.pending || backend.dirty
                    Layout.maximumWidth: win.width * .38
                    text: win.toastText || (backend.dirty ? qsTr("Unsaved changes") : qsTr("Restart to apply settings"))
                    color: win.accent
                }
                Mono {
                    visible: win.info.temp !== undefined && !win.toastText
                    text: "GPU  " + win.info.gpu + "%   " + win.info.temp + "°C"
                }
            }
        }
    }

    readonly property var groups: [[["max-context", qsTr("Context window"), qsTr("Maximum tokens shared by the prompt and reply.")], ["kv", qsTr("KV cache"), qsTr("Lower precision leaves more memory for model weights.")], ["vram-reserve-mib", qsTr("GPU reserve · MiB"), qsTr("Leave room for the desktop and GPU operations.")], ["ram-reserve-mib", qsTr("RAM reserve · MiB"), qsTr("System memory kept available for other applications.")], ["ple-io", qsTr("Embedding table"), qsTr("Direct reads from disk. RAM pins about 11 GiB in memory.")], ["vision", qsTr("Image input"), qsTr("Dynamic loads the vision encoder when an image arrives.")], ["spec", qsTr("Draft window"), qsTr("Number of tokens to verify at once. Zero disables drafting.")], ["max-running", qsTr("Parallel requests"), qsTr("More slots use more memory. Excess requests queue.")]], [["reasoning-effort", qsTr("Reasoning effort"), qsTr("Default thinking depth when a client leaves it unspecified.")], ["temperature", qsTr("Temperature"), qsTr("Higher values make the output more varied.")], ["top-p", "Top P", qsTr("Keep tokens up to this cumulative probability.")], ["min-p", "Min P", qsTr("Prune unlikely tokens relative to the leading choice.")], ["top-k", "Top K", qsTr("Limit choices to the K most likely tokens. Zero disables the limit.")], ["presence-penalty", qsTr("Presence penalty"), qsTr("Positive values encourage new topics.")], ["repetition-penalty", qsTr("Repetition penalty"), qsTr("Values above one discourage repeated phrases.")]], [["access", qsTr("Listen address"), qsTr("Anyone allows every device that can reach this computer. LAN allows only %1.").arg(backend.schema.access[1][1])], ["api-key", qsTr("API key"), qsTr("Optional. Clients then have to send it. Leave it empty to allow access without a key.")], ["port", qsTr("Server port"), qsTr("LAN access requires a matching firewall rule.")], ["idle-unload", qsTr("Stop when idle"), qsTr("Unload the model after inactivity.")], ["open-chat", qsTr("Open chat on start"), qsTr("Launch the browser when the model is ready.")], ["superwhisper-offload", qsTr("Superwhisper offload"), qsTr("Dictation uses Cloud while the server runs, so the model gets its GPU memory. Your local mode comes back when it stops.")]]]
    component SettingRow: Item {
        id: setting
        required property var entry
        readonly property string field: entry[0]
        readonly property var rule: backend.schema[field] || []
        readonly property var value: win.draft[field]
        readonly property bool choice: rule.length === 2
        readonly property bool numeric: rule.length === 4
        readonly property bool toggle: typeof rule[0] === "boolean"
        readonly property bool integer: numeric && rule[3] >= 1
        function display(v: var): string {
            if (field === "access")
                return v === "127.0.0.1" ? v : "0.0.0.0 · " + (v === "0.0.0.0/0" ? qsTr("Anyone") : "LAN");
            if (field === "idle-unload")
                return v === 0 ? qsTr("Never") : qsTr("%1 min").arg(v / 60);
            if (field === "max-context")
                return win.format(v, 0);
            if (toggle)
                return v ? qsTr("On") : qsTr("Off");
            const words = {
                "off": qsTr("Off"),
                "dynamic": qsTr("Dynamic"),
                "ram": "RAM",
                "direct": qsTr("Direct"),
                "low": qsTr("Low"),
                "high": qsTr("High"),
                "none": qsTr("Off"),
                "xhigh": qsTr("Extra high")
            };
            return words[v] || String(v);
        }
        implicitHeight: Math.max(59, explanation.implicitHeight + 16)
        Rectangle {
            anchors.bottom: parent.bottom
            height: 1
            width: parent.width
            color: win.edge
        }
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 20
            anchors.rightMargin: 22
            spacing: 14
            ColumnLayout {
                id: explanation
                Layout.fillWidth: true
                spacing: 4
                Txt {
                    text: setting.entry[1]
                    font.weight: Font.DemiBold
                    Layout.fillWidth: true
                }
                Small {
                    text: setting.entry[2]
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                }
            }
            Switch {
                objectName: setting.field + "-switch"
                visible: setting.toggle
                checked: !!setting.value
                onClicked: backend.change(setting.field, checked)
            }
            ComboBox {
                id: box
                visible: setting.choice && !setting.toggle
                Layout.preferredWidth: win.fieldWidth
                Layout.preferredHeight: 38
                objectName: setting.field + "-choice"
                model: setting.choice ? setting.rule[1].map(v => setting.display(v)) : []
                currentIndex: setting.choice ? setting.rule[1].indexOf(setting.value) : -1
                onActivated: i => backend.change(setting.field, setting.rule[1][i])
                font.pixelSize: win.base + 2
                Material.roundedScale: theme.radius
                background: Rectangle {
                    color: win.shade
                    radius: Math.min(4, theme.radius)
                    border.color: box.activeFocus ? win.accent : win.edge
                }
                contentItem: Txt {
                    leftPadding: 12
                    rightPadding: 30
                    text: box.displayText
                }
            }
            Loader {
                active: setting.field === "api-key"
                visible: active
                sourceComponent: KeyField {}
            }
            Slider {
                id: range
                visible: setting.numeric && setting.field !== "port"
                Layout.preferredWidth: win.width < 900 ? 140 : 210
                from: setting.numeric ? setting.rule[1] : 0
                to: setting.numeric ? setting.rule[2] : 1
                stepSize: setting.numeric ? setting.rule[3] : 1
                value: setting.numeric ? Number(setting.value) : 0
                onMoved: backend.change(setting.field, Math.round(value * 100) / 100)
            }
            TextField {
                id: number
                visible: setting.numeric
                objectName: setting.field + "-input"
                Layout.preferredWidth: setting.field === "port" ? win.fieldWidth : 84
                Layout.preferredHeight: 38
                font.family: "Adwaita Mono"
                font.pixelSize: win.base + 1
                color: acceptableInput ? win.ink : win.bad
                padding: 6
                topPadding: 0
                bottomPadding: 0
                verticalAlignment: TextInput.AlignVCenter
                horizontalAlignment: TextInput.AlignHCenter
                selectByMouse: true
                background: Rectangle {
                    color: win.shade
                    radius: Math.min(4, theme.radius)
                    border.color: number.activeFocus ? win.accent : win.edge
                }
                validator: DoubleValidator {
                    bottom: range.from
                    top: range.to
                    decimals: setting.integer ? 0 : 2
                    notation: DoubleValidator.StandardNotation
                }
                function restoreText() {
                    text = !setting.numeric ? "" : Number(setting.value).toLocaleString(Qt.locale(), "f", setting.integer ? 0 : 2).split(Qt.locale().groupSeparator).join("");
                }
                Component.onCompleted: restoreText()
                Connections {
                    target: setting
                    function onValueChanged() {
                        if (!number.activeFocus)
                            number.restoreText();
                    }
                }
                onTextEdited: if (acceptableInput)
                    backend.change(setting.field, Number.fromLocaleString(Qt.locale(), text))
                onActiveFocusChanged: if (!activeFocus) {
                    if (!acceptableInput && visible)
                        win.toast(qsTr("Out of range. Kept the last valid value."));
                    restoreText();
                }
                onAccepted: win.contentItem.forceActiveFocus()
            }
        }
    }

    component KeyField: RowLayout {
        spacing: 6
        Btn {
            visible: !!keyText.text
            glyph: keyText.shown ? "\uf070" : "\uf06e"
            hint: keyText.shown ? qsTr("Hide key") : qsTr("Show key")
            ghost: true
            onClicked: keyText.shown = !keyText.shown
        }
        TextField {
            id: keyText
            property bool shown: false
            readonly property bool fits: backend.valid("api-key", text.trim())
            objectName: "apiKey"
            Accessible.name: qsTr("API key")
            Layout.preferredWidth: win.fieldWidth
            Layout.preferredHeight: 38
            echoMode: shown ? TextInput.Normal : TextInput.Password
            placeholderText: text || activeFocus ? "" : qsTr("No key")
            font.family: "Adwaita Mono"
            font.pixelSize: win.base + 1
            color: fits ? win.ink : win.bad
            padding: 6
            topPadding: 0
            bottomPadding: 0
            verticalAlignment: TextInput.AlignVCenter
            horizontalAlignment: TextInput.AlignHCenter
            selectByMouse: true
            background: Rectangle {
                color: win.shade
                radius: Math.min(4, theme.radius)
                border.color: keyText.activeFocus ? win.accent : win.edge
            }
            function restoreText() {
                text = win.draft["api-key"];
            }
            Component.onCompleted: restoreText()
            Connections {
                target: win
                function onDraftChanged() {
                    if (!keyText.activeFocus)
                        keyText.restoreText();
                }
            }
            onTextEdited: if (fits)
                backend.change("api-key", text.trim())
            onActiveFocusChanged: if (!activeFocus) {
                if (!fits)
                    win.toast(qsTr("A key can't contain spaces or accents. Kept the last valid one."));
                restoreText();
            }
            onAccepted: win.contentItem.forceActiveFocus()
        }
    }

    component Sheet: Popup {
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 24
        background: Rectangle {
            color: theme.background
            radius: theme.radius
            border.color: win.edge
        }
    }
    Sheet {
        id: historyBox
        objectName: "historyBox"
        width: Math.min(880, win.width - 48)
        height: Math.min(540, win.height - 48)
        ColumnLayout {
            anchors.fill: parent
            spacing: 12
            LayoutMirroring.enabled: win.rtl
            LayoutMirroring.childrenInherit: true
            RowLayout {
                Txt {
                    Layout.fillWidth: true
                    text: qsTr("Request history")
                    font.pixelSize: win.base + 8
                    font.bold: true
                }
                Mono {
                    text: qsTr("%1 active · %2 queued").arg(win.clients.length).arg(win.activity.queued || 0)
                    color: win.accent
                }
                Btn {
                    glyph: "\uf00d"
                    ghost: true
                    hint: qsTr("Dismiss")
                    onClicked: historyBox.close()
                }
            }
            Small {
                Layout.fillWidth: true
                text: win.generating ? win.clientName + "   ·   " + win.tokens(win.liveRate) + " tok/s" : qsTr("Last 12 completed requests in this session")
                color: win.generating ? win.good : win.subtle
                wrapMode: Text.Wrap
            }
            component RequestRow: RowLayout {
                property var entry
                readonly property bool heading: !entry
                spacing: 10
                Mono {
                    Layout.preferredWidth: 78
                    text: heading ? qsTr("Started") : Qt.formatTime(new Date(entry.time * 1000), "hh:mm:ss")
                }
                Txt {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 180
                    color: heading ? win.subtle : win.ink
                    text: heading ? qsTr("Source") : win.sourceLabel(entry)
                    HoverHandler { id: overClient }
                    ToolTip.visible: !heading && overClient.hovered
                    ToolTip.text: heading ? "" : win.sourceLabel(entry)
                }
                Mono {
                    Layout.preferredWidth: historyBox.width > 780 ? 172 : 120
                    text: heading ? qsTr("Endpoint") : (entry.path || "").replace(/^\/v1\//, "")
                }
                Mono {
                    Layout.preferredWidth: 75
                    horizontalAlignment: Text.AlignRight
                    text: heading ? qsTr("Input") : win.format(entry.prompt_tokens || 0, 0)
                }
                Mono {
                    Layout.preferredWidth: 72
                    horizontalAlignment: Text.AlignRight
                    text: heading ? qsTr("Output") : win.format(entry.output_tokens || 0, 0)
                }
                Mono {
                    Layout.preferredWidth: 78
                    horizontalAlignment: Text.AlignRight
                    color: heading ? win.subtle : win.good
                    text: heading ? "tok/s" : win.tokens(entry.decode_tok_s)
                }
            }
            RequestRow { Layout.fillWidth: true; Layout.rightMargin: 12 }
            Rule {}
            ListView {
                id: requestList
                clip: true
                Layout.fillHeight: true
                Layout.fillWidth: true
                model: win.requests
                ScrollBar.vertical: ScrollBar {}
                delegate: RequestRow {
                    required property var modelData
                    width: requestList.width - 12
                    height: 36
                    entry: modelData
                }
                Small {
                    anchors.centerIn: parent
                    visible: requestList.count === 0
                    text: win.idleLabel
                }
            }
        }
    }
    Sheet {
        id: vramBox
        objectName: "vramBox"
        width: Math.min(800, win.width - 48)
        height: Math.min(560, win.height - 48)
        property string message
        property bool failed: false
        property var target: ({})
        readonly property var card: backend.vram
        readonly property var reasons: ({
            server: qsTr("The running server. Stop it in the main window."),
            app: qsTr("This window"),
            desktop: qsTr("Part of the desktop"),
            foreign: qsTr("Runs as another user"),
            superwhisper: qsTr("Unloads its models but keeps running.")
        })
        function end(program: var) {
            message = "";
            target = program;
            backend.endProgram(program.key);
        }
        onAboutToShow: {
            message = "";
            backend.watchVram(true);
        }
        onClosed: backend.watchVram(false)
        ListModel {
            id: programs
        }
        Connections {
            target: backend
            function onVramChanged() {
                // Update the rows in place, so the list keeps its scroll position.
                const rows = backend.vram.programs || [];
                if (programs.count > rows.length)
                    programs.remove(rows.length, programs.count - rows.length);
                rows.forEach((row, i) => i < programs.count ? programs.set(i, row) : programs.append(row));
            }
            function onProgramEnded(key: string, ok: bool, message: string) {
                vramBox.failed = !ok;
                vramBox.message = !ok ? message : vramBox.target.kind === "superwhisper" ? qsTr("Superwhisper unloaded its models.") : qsTr("%1 closed.").arg(vramBox.target.name);
            }
        }
        ColumnLayout {
            anchors.fill: parent
            spacing: 12
            LayoutMirroring.enabled: win.rtl
            LayoutMirroring.childrenInherit: true
            RowLayout {
                Txt {
                    Layout.fillWidth: true
                    text: qsTr("What uses GPU memory")
                    font.pixelSize: win.base + 8
                    font.bold: true
                }
                Mono {
                    objectName: "vramFree"
                    visible: !!vramBox.card.total
                    text: qsTr("%1 of %2 GiB free").arg(win.format((vramBox.card.free || 0) / 1024, 1)).arg(win.format((vramBox.card.total || 0) / 1024, 1))
                    color: win.accent
                }
                Btn {
                    glyph: "\uf00d"
                    ghost: true
                    hint: qsTr("Dismiss")
                    onClicked: vramBox.close()
                }
            }
            Small {
                objectName: "vramMessage"
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: vramBox.card.error || vramBox.message || (win.live ? qsTr("The running server keeps the size it started with. Restart it to use memory you free now.") : qsTr("The server takes what is free when it starts, so free memory first."))
                color: vramBox.card.error || vramBox.message && vramBox.failed ? win.bad : vramBox.message ? win.good : win.subtle
            }
            Rule {}
            ListView {
                id: programList
                objectName: "programList"
                clip: true
                Layout.fillHeight: true
                Layout.fillWidth: true
                model: programs
                ScrollBar.vertical: ScrollBar {
                    policy: programList.contentHeight > programList.height ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded
                }
                delegate: RowLayout {
                    id: line
                    required property string key
                    required property string name
                    required property string detail
                    required property string kind
                    required property real memory
                    width: programList.width - 20
                    height: 54
                    spacing: 14
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1
                        Txt {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignLeft
                            text: line.name
                            font.weight: Font.DemiBold
                        }
                        Small {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignLeft
                            text: vramBox.reasons[line.kind] || line.detail
                        }
                    }
                    Rectangle {
                        Layout.preferredWidth: vramBox.width > 720 ? 120 : 70
                        implicitHeight: 5
                        radius: Math.min(2, theme.radius)
                        color: win.edge
                        Rectangle {
                            anchors.left: parent.left
                            height: parent.height
                            width: parent.width * Math.min(1, line.memory / (vramBox.card.total || line.memory || 1))
                            radius: parent.radius
                            color: win.accent
                        }
                    }
                    Mono {
                        Layout.preferredWidth: 76
                        horizontalAlignment: Text.AlignRight
                        color: win.ink
                        text: line.memory ? win.memory(line.memory) : "—"
                    }
                    Btn {
                        objectName: "end-" + line.name
                        Layout.preferredWidth: 88
                        h: 32
                        text: backend.ending === line.key ? qsTr("Closing") : line.kind === "superwhisper" ? qsTr("Unload") : qsTr("Kill")
                        enabled: !backend.ending && (line.kind === "program" || line.kind === "superwhisper")
                        onClicked: {
                            const program = {key: line.key, name: line.name, detail: line.detail, memory: line.memory, kind: line.kind};
                            if (line.kind === "superwhisper")
                                vramBox.end(program);
                            else
                                killBox.ask(program);
                        }
                    }
                }
                Small {
                    anchors.centerIn: parent
                    visible: programList.count === 0 && !vramBox.card.error
                    text: vramBox.card.programs ? qsTr("No program uses GPU memory.") : qsTr("Checking")
                }
            }
        }
    }
    Sheet {
        id: killBox
        objectName: "killBox"
        property var program: ({})
        // Without this the main window gets the keyboard, and Escape no longer closes the list.
        onClosed: vramBox.forceActiveFocus()
        function ask(choice: var) {
            program = choice;
            open();
        }
        ColumnLayout {
            spacing: 18
            LayoutMirroring.enabled: win.rtl
            LayoutMirroring.childrenInherit: true
            Txt {
                Layout.fillWidth: true
                Layout.maximumWidth: 450
                text: qsTr("Kill %1?").arg(killBox.program.name || "")
                font.pixelSize: win.base + 6
                font.bold: true
            }
            Small {
                Layout.fillWidth: true
                Layout.maximumWidth: 450
                visible: !!killBox.program.detail
                color: win.ink
                horizontalAlignment: Text.AlignLeft
                text: killBox.program.detail || ""
            }
            Small {
                Layout.fillWidth: true
                Layout.preferredWidth: 450
                wrapMode: Text.Wrap
                text: qsTr("It closes along with everything running in it. Unsaved work is lost. This frees about %1.").arg(win.memory(killBox.program.memory || 0))
            }
            RowLayout {
                Btn {
                    text: qsTr("Cancel")
                    onClicked: killBox.close()
                }
                Item {
                    Layout.fillWidth: true
                }
                Btn {
                    objectName: "confirmKill"
                    text: qsTr("Kill")
                    solid: true
                    tone: win.bad
                    onClicked: {
                        killBox.close();
                        vramBox.end(killBox.program);
                    }
                }
            }
        }
    }
    Sheet {
        id: help
        objectName: "help"
        ColumnLayout {
            spacing: 13
            LayoutMirroring.enabled: win.rtl
            LayoutMirroring.childrenInherit: true
            RowLayout {
                Txt {
                    text: qsTr("Keyboard shortcuts")
                    font.pixelSize: win.base + 7
                    font.bold: true
                    Layout.fillWidth: true
                }
                Btn {
                    glyph: "\uf00d"
                    ghost: true
                    hint: qsTr("Dismiss")
                    onClicked: help.close()
                }
            }
            Repeater {
                model: [["Ctrl + Enter", qsTr("Start or stop")], ["Ctrl + R", qsTr("Restart")], ["Ctrl + O", qsTr("Open chat")], ["Ctrl + 1 / 2 / 3 / 4", qsTr("Engine, sampling, service, runtime")], ["Ctrl + ,", qsTr("Toggle settings")], ["Ctrl + S", qsTr("Save")], ["Ctrl + Z / Ctrl + Shift + Z", qsTr("Undo or redo")], ["Ctrl + F", qsTr("Filter log")], ["Ctrl + L", qsTr("Toggle full log")], ["Ctrl + M", qsTr("Request history")], ["Ctrl + G", qsTr("What uses GPU memory")], ["F1", qsTr("Keyboard shortcuts")], ["Ctrl + Q", qsTr("Quit")]]
                delegate: RowLayout {
                    required property var modelData
                    spacing: 18
                    Mono {
                        Layout.preferredWidth: 215
                        color: win.accent
                        text: modelData[0]
                    }
                    Txt {
                        text: modelData[1]
                    }
                }
            }
        }
    }
    Sheet {
        id: discard
        objectName: "discard"
        ColumnLayout {
            spacing: 20
            LayoutMirroring.enabled: win.rtl
            LayoutMirroring.childrenInherit: true
            Txt {
                text: qsTr("Discard unsaved settings?")
                font.pixelSize: win.base + 6
                font.bold: true
            }
            RowLayout {
                Btn {
                    text: qsTr("Keep editing")
                    onClicked: discard.close()
                }
                Btn {
                    text: qsTr("Discard")
                    onClicked: {
                        backend.reset(false);
                        discard.close();
                        win.configuring = false;
                    }
                }
            }
        }
    }
    Sheet {
        id: cleanBox
        objectName: "cleanBox"
        ColumnLayout {
            spacing: 18
            LayoutMirroring.enabled: win.rtl
            LayoutMirroring.childrenInherit: true
            Txt {
                text: qsTr("Delete unused Basalt versions?")
                font.pixelSize: win.base + 6
                font.bold: true
            }
            Small {
                Layout.fillWidth: true
                Layout.preferredWidth: 450
                wrapMode: Text.Wrap
                text: qsTr("This deletes %1 and keeps %2. To go back to a deleted version, you have to download it again.")
                      .arg(win.unusedVersions.join(", ")).arg(win.info.runtime || "")
            }
            RowLayout {
                Btn {
                    text: qsTr("Cancel")
                    onClicked: cleanBox.close()
                }
                Item {
                    Layout.fillWidth: true
                }
                Btn {
                    objectName: "confirmClean"
                    text: qsTr("Delete")
                    solid: true
                    tone: win.bad
                    onClicked: {
                        cleanBox.close();
                        backend.run("runtime-clean");
                    }
                }
            }
        }
    }
    Sheet {
        id: exitBox
        objectName: "exitBox"
        ColumnLayout {
            spacing: 18
            LayoutMirroring.enabled: win.rtl
            LayoutMirroring.childrenInherit: true
            Txt {
                text: win.live ? qsTr("Stop OmaBasalt before closing?") : qsTr("Discard unsaved settings?")
                font.pixelSize: win.base + 6
                font.bold: true
            }
            Small {
                visible: win.live
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                Layout.preferredWidth: 450
                text: win.offload ? qsTr("Keeping OmaBasalt running also keeps Superwhisper in Cloud mode. Reopen OmaBasalt to manage it.") : qsTr("The server keeps running without this window. Reopen OmaBasalt to manage it.")
            }
            Small {
                visible: win.live && backend.dirty
                text: qsTr("Closing discards unsaved settings.")
                color: theme.colors.yellow
            }
            RowLayout {
                Btn {
                    text: qsTr("Cancel")
                    onClicked: exitBox.close()
                }
                Item {
                    Layout.fillWidth: true
                }
                Btn {
                    text: win.live ? qsTr("Keep running") : qsTr("Discard")
                    onClicked: {
                        win.allowExit = true;
                        win.close();
                    }
                }
                Btn {
                    text: qsTr("Stop & close")
                    solid: true
                    visible: win.live
                    onClicked: {
                        exitBox.close();
                        win.quitAfter = true;
                        backend.run("stop");
                    }
                }
            }
        }
    }
}
