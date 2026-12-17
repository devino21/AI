#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

#include <QJSEngine>
#include <QJsonArray>
#include <QSignalSpy>
#include <QStandardPaths>

#include "backend.h"
#include "plugin.h"
#include "rules.h"
#include "setup.h"
#include "theme.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

// A command on the fake PATH: a bash script that logs its arguments to
// calls.log beside it, then runs body.
void fakeCommand(const QString &directory, const QString &name, const QByteArray &body) {
    const QString path = directory + "/" + name;
    write(path, "#!/bin/bash\nFAKE='" + directory.toUtf8() + "'\necho \"" + name.toUtf8() + " $*\" >> \"$FAKE/calls.log\"\n" + body + "\n");
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
}

QString readText(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

// Runs the dock plugin's WinDockModel.js, as the dock and the window do.
QJSValue model(QJSEngine &engine) {
    QFile file(":/plugin/WinDockModel.js");
    if (!file.open(QIODevice::ReadOnly)) return {};
    engine.evaluate(QString::fromUtf8(file.readAll()), "WinDockModel.js");
    return engine.globalObject();
}

} // namespace

class OmaWinDockTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    // Every test runs against a config, data folder and PATH of its own, so
    // nothing reaches the desktop it runs on: the omarchy commands it calls
    // are fakes that log what they were asked.
    void init() {
        m_home.reset(new QTemporaryDir);
        QVERIFY(m_home->isValid());
        m_fake = m_home->path() + "/bin";
        QDir().mkpath(m_fake);
        QDir().mkpath(m_home->path() + "/config/omarchy");
        QDir().mkpath(m_home->path() + "/omarchy/config/omarchy");
        qputenv("XDG_CONFIG_HOME", (m_home->path() + "/config").toUtf8());
        qputenv("XDG_DATA_HOME", (m_home->path() + "/data").toUtf8());
        qputenv("XDG_DATA_DIRS", (m_home->path() + "/data").toUtf8());
        qputenv("OMARCHY_PATH", (m_home->path() + "/omarchy").toUtf8());
        // Nothing else on the PATH, so a command the code calls that has no
        // fake fails rather than reaching the real desktop; the fakes and the
        // theme's tests use only cat and rm.
        qputenv("PATH", m_fake.toUtf8());
        for (const QString tool : {"cat", "rm"})
            QFile::link(QStandardPaths::findExecutable(tool, {"/usr/bin", "/bin"}), m_fake + "/" + tool);

        // The shell answers OmaWinDock's status call only while it runs it.
        fakeCommand(m_fake, "omarchy-shell",
                    "if [[ $1 == omarchy.dock && $2 == status && -f \"$FAKE/running\" ]]; then\n"
                    "  v=$(cat \"$FAKE/running\"); echo \"{\\\"dock\\\":\\\"omawindock\\\",\\\"version\\\":\\\"${v:-" OMAWINDOCK_VERSION "}\\\"}\"\n"
                    "elif [[ $1 == omarchy.dock ]]; then echo 'Function not found.'; exit 1; fi");
        // Turning the plugin on fails once as the shell is still scanning,
        // then lists it in shell.json the way the shell does.
        fakeCommand(m_fake, "omarchy-plugin-enable",
                    "if [[ ! -f \"$FAKE/scanned\" ]]; then : > \"$FAKE/scanned\"; "
                    "echo \"omarchy-plugin-enable: plugin '$1' is not known; run: omarchy-shell shell rescanPlugins\" >&2; exit 1; fi\n"
                    "echo '{\"plugins\":[{\"id\":\"omawindock.dock\"}],\"disabledPlugins\":[\"omarchy.dock\"]}' > \"$XDG_CONFIG_HOME/omarchy/shell.json\"\n"
                    "[[ -f \"$FAKE/running\" ]] || : > \"$FAKE/running\"");
        fakeCommand(m_fake, "omarchy-plugin-disable",
                    "echo '{\"plugins\":[]}' > \"$XDG_CONFIG_HOME/omarchy/shell.json\"; rm -f \"$FAKE/running\"");
        fakeCommand(m_fake, "omarchy-restart-shell", "");
        fakeCommand(m_fake, "omarchy-dock", "");
        fakeCommand(m_fake, "hyprctl",
                    "if [[ $1 == monitors ]]; then echo '[{\"name\":\"HDMI-A-1\"},{\"name\":\"DP-1\"}]'; else echo '{\"int\":0}'; fi");
    }

    void cleanup() { m_home.reset(); }

    void rulesAreTheDocksOwn() {
        Rules rules;
        QVERIFY(rules.valid());
        // The app and the dock it ships are one release.
        QCOMPARE(rules.release(), QString(OMAWINDOCK_VERSION));
        const QVariantMap defaults = rules.defaults();
        QCOMPARE(defaults.value("iconSize").toInt(), 36);
        QCOMPARE(defaults.value("indicatorColor").toString(), QString("blue"));
        QCOMPARE(defaults.value("previews").toBool(), true);
        QCOMPARE(defaults.value("alignment").toString(), QString("center"));

        // Out of range, of the wrong type, or unknown: each falls back or
        // is kept in range, and the rest of the settings stay.
        const QVariantMap tidy = rules.normalize({{"iconSize", 200}, {"alignment", "START"}, {"previews", "yes"},
                                                  {"customColor", "#abc"}, {"displays", "DP-1"}, {"bogus", 1}});
        QCOMPARE(tidy.value("iconSize").toInt(), 64);
        QCOMPARE(tidy.value("alignment").toString(), QString("start"));
        QCOMPARE(tidy.value("previews").toBool(), true);
        QCOMPARE(tidy.value("customColor").toString(), QString("#AABBCC"));
        QCOMPARE(tidy.value("displays").toString(), QString("DP-1"));
        QVERIFY(!tidy.contains("bogus"));
        QCOMPARE(rules.normalize({{"displays", "a b; rm"}}).value("displays").toString(), QString("all"));
        // 1.1's settings: the shelf, the hover effects and the flash color.
        QCOMPARE(defaults.value("shelfStyle").toString(), QString("glass"));
        QCOMPARE(defaults.value("shelfOpacity").toInt(), 35);
        QCOMPARE(defaults.value("urgentColor").toString(), QString());  // the theme's
        const QVariantMap more = rules.normalize({{"hoverEffect", "magnify"}, {"shelfStyle", "TINTED"},
                                                  {"shelfOpacity", 5}, {"urgentColor", "#f80"}});
        QCOMPARE(more.value("hoverEffect").toString(), QString("magnify"));
        QCOMPARE(more.value("shelfStyle").toString(), QString("tinted"));
        QCOMPARE(more.value("shelfOpacity").toInt(), 30);
        QCOMPARE(more.value("urgentColor").toString(), QString("#FF8800"));
        for (const QString effect : {"highlight", "grow", "grow-large", "magnify", "lift", "none"})
            QCOMPARE(rules.normalize({{"hoverEffect", effect}}).value("hoverEffect").toString(), effect);
        QCOMPARE(rules.normalize({{"hoverEffect", "spin"}}).value("hoverEffect").toString(), QString("highlight"));
        QCOMPARE(rules.normalize({{"urgentColor", "red"}}).value("urgentColor").toString(), QString());

        // A broken file gives the defaults, as it does to the dock.
        QCOMPARE(rules.parse("{ not json"), defaults);
        QCOMPARE(rules.iconSizePreset("large"), 48);
    }

    void modelDrawsTheWindowsLine() {
        QJSEngine engine;
        const QJSValue m = model(engine);
        // Short while open, long with focus, even, and never a speck.
        const int open = m.property("indicatorLength").call({36, false}).toInt();
        const int focused = m.property("indicatorLength").call({36, true}).toInt();
        QVERIFY(focused > open * 2);
        QCOMPARE(open % 2, 0);
        QCOMPARE(focused % 2, 0);
        QVERIFY(m.property("indicatorLength").call({8, false}).toInt() >= 6);
        // Windows' blue, the deeper one on a light theme.
        QCOMPARE(m.property("indicatorColor").call({engine.toScriptValue(QVariantMap{{"indicatorColor", "blue"}}), "#123456", false}).toString(), QString("#4CC2FF"));
        QCOMPARE(m.property("indicatorColor").call({engine.toScriptValue(QVariantMap{{"indicatorColor", "blue"}}), "#123456", true}).toString(), QString("#005FB8"));
        QCOMPARE(m.property("indicatorColor").call({engine.toScriptValue(QVariantMap{{"indicatorColor", "accent"}}), "#123456", true}).toString(), QString("#123456"));
        QCOMPARE(m.property("indicatorColor").call({engine.toScriptValue(QVariantMap{{"indicatorColor", "custom"}, {"customColor", "#e3008c"}}), "#123456", true}).toString(), QString("#E3008C"));
    }

    void modelDrawsHoverEffectsAndShelves() {
        QJSEngine engine;
        const QJSValue m = model(engine);
        const QJSValue scale = m.property("hoverScale");
        // Grow, grow larger, and the magnifying wave fading over two neighbours.
        QCOMPARE(scale.call({"grow", 0}).toNumber(), 1.15);
        QVERIFY(scale.call({"grow-large", 0}).toNumber() > scale.call({"grow", 0}).toNumber());
        QCOMPARE(scale.call({"grow", 1}).toNumber(), 1.0);
        const double wave0 = scale.call({"magnify", 0}).toNumber(), wave1 = scale.call({"magnify", 1}).toNumber();
        const double wave2 = scale.call({"magnify", 2}).toNumber(), wave3 = scale.call({"magnify", 3}).toNumber();
        QVERIFY(wave0 > wave1 && wave1 > wave2 && wave2 > wave3);
        QCOMPARE(wave3, 1.0);
        for (const QString still : {"highlight", "lift", "none"})
            QCOMPARE(scale.call({still, 0}).toNumber(), 1.0);
        QCOMPARE(scale.call({"magnify", -1}).toNumber(), 1.0);
        QVERIFY(m.property("hoverLift").call({"lift", 0, 36}).toInt() > 0);
        QCOMPARE(m.property("hoverLift").call({"lift", 1, 36}).toInt(), 0);

        // Solid is opaque; glass takes the opacity; a tint moves toward the line.
        auto settings = [&](const QString &style, int opacity) {
            return engine.toScriptValue(QVariantMap{{"shelfStyle", style}, {"shelfOpacity", opacity}});
        };
        const QJSValue fill = m.property("shelfFill");
        QCOMPARE(fill.call({settings("solid", 40), "#000000", "#4CC2FF"}).property(3).toNumber(), 1.0);
        QCOMPARE(fill.call({settings("glass", 40), "#000000", "#4CC2FF"}).property(3).toNumber(), 0.4);
        QVERIFY(fill.call({settings("tinted", 40), "#000000", "#4CC2FF"}).property(2).toNumber() > 0.3);
        // Qt writes a color with its alpha first; the shelf reads both forms.
        QCOMPARE(fill.call({settings("solid", 40), "#FF102030", "#4CC2FF"}).property(0).toNumber(), 0x10 / 255.0);

        // The flash color: the user's, or the theme's when none is set.
        const QJSValue urgent = m.property("urgentColor");
        QCOMPARE(urgent.call({engine.toScriptValue(QVariantMap{{"urgentColor", "#00ff00"}}), "#FF0000"}).toString(), QString("#00FF00"));
        QCOMPARE(urgent.call({engine.toScriptValue(QVariantMap{{"urgentColor", ""}}), "#FF0000"}).toString(), QString("#FF0000"));
    }

    void modelBuildsTheHoneycomb() {
        QJSEngine engine;
        const QJSValue m = model(engine);
        // White at the center, a full ring of six cells per step out, every
        // cell its own place, and colors that are all #RRGGBB.
        const QVariantList cells = m.property("honeycomb").call({6}).toVariant().toList();
        QCOMPARE(cells.size(), 1 + 3 * 6 * 7);
        QCOMPARE(cells.first().toMap().value("color").toString(), QString("#FFFFFF"));
        QSet<QString> places;
        QSet<QString> colors;
        static const QRegularExpression hex("^#[0-9A-F]{6}$");
        for (const QVariant &cell : cells) {
            const QVariantMap c = cell.toMap();
            places << c.value("q").toString() + "," + c.value("r").toString();
            colors << c.value("color").toString();
            QVERIFY2(hex.match(c.value("color").toString()).hasMatch(), qPrintable(c.value("color").toString()));
        }
        QCOMPARE(places.size(), cells.size());
        QVERIFY(colors.size() > cells.size() * 0.9);
        const QStringList grays = m.property("grays").call({11}).toVariant().toStringList();
        QCOMPARE(grays.first(), QString("#FFFFFF"));
        QCOMPARE(grays.last(), QString("#000000"));
    }

    void modelFitsPreviewsAlongTheDock() {
        QJSEngine engine;
        const QJSValue fit = model(engine).property("fitPreviews");
        QJSValue few = fit.call({3, 228, 1900, 4});
        QCOMPARE(few.property("width").toInt(), 228);
        QCOMPARE(few.property("shown").toInt(), 3);
        // Narrower to fit, and past the narrowest, only as many as fit.
        QJSValue many = fit.call({12, 228, 1900, 4});
        QVERIFY(many.property("width").toInt() < 228);
        QCOMPARE(many.property("shown").toInt(), 12);
        QJSValue crowd = fit.call({40, 228, 1900, 4});
        QCOMPARE(crowd.property("width").toInt(), 112);
        QVERIFY(crowd.property("shown").toInt() < 40);
        QVERIFY(crowd.property("shown").toInt() * 116 <= 1904);
    }

    void modelPicksDisplaysAndClicks() {
        QJSEngine engine;
        const QJSValue m = model(engine);
        const QJSValue shows = m.property("showsOnDisplay");
        const QJSValue names = engine.toScriptValue(QStringList{"DP-1", "HDMI-A-1"});
        QVERIFY(shows.call({"all", "DP-1", "HDMI-A-1", names}).toBool());
        QVERIFY(!shows.call({"focused", "DP-1", "HDMI-A-1", names}).toBool());
        QVERIFY(shows.call({"focused", "HDMI-A-1", "HDMI-A-1", names}).toBool());
        QVERIFY(shows.call({"DP-1", "DP-1", "HDMI-A-1", names}).toBool());
        QVERIFY(!shows.call({"DP-1", "HDMI-A-1", "HDMI-A-1", names}).toBool());
        // A display that isn't connected leaves the dock everywhere.
        QVERIFY(shows.call({"DP-9", "HDMI-A-1", "HDMI-A-1", names}).toBool());

        // Windows' click: only the app's single window here, in focus, minimizes.
        const QJSValue target = m.property("minimizeTarget");
        auto windows = [&](const QVariantList &list) { return engine.toScriptValue(list); };
        QCOMPARE(target.call({windows({QVariantMap{{"workspaceId", 1}, {"minimized", false}, {"activated", true}}}), 1}).toInt(), 0);
        QCOMPARE(target.call({windows({QVariantMap{{"workspaceId", 1}, {"minimized", false}, {"activated", false}}}), 1}).toInt(), -1);
        QCOMPARE(target.call({windows({QVariantMap{{"workspaceId", 2}, {"minimized", false}, {"activated", true}}}), 1}).toInt(), -1);
        QCOMPARE(target.call({windows({QVariantMap{{"workspaceId", 1}, {"activated", true}}, QVariantMap{{"workspaceId", 1}, {"activated", false}}}), 1}).toInt(), -1);

        // Attention is kept by bare address, whichever way Hyprland writes it.
        QJSValue urgent = m.property("withUrgent").call({engine.newObject(), "0xABC123"});
        QVERIFY(m.property("anyUrgent").call({urgent, windows({QVariantMap{{"address", "abc123"}}})}).toBool());
        urgent = m.property("withoutUrgent").call({urgent, "abc123"});
        QVERIFY(!m.property("anyUrgent").call({urgent, windows({QVariantMap{{"address", "0xabc123"}}})}).toBool());
    }

    void modelKeepsPreviewsOpenAlongTheDock() {
        QJSEngine engine;
        const QJSValue m = model(engine);
        const QJSValue enter = m.property("hoverEnter"), leave = m.property("hoverLeave");
        const QJSValue mayClose = m.property("previewsMayClose");
        // Moving from Files to Terminal, Qt reports Terminal's enter before
        // Files' leave: the late leave must not close Terminal's previews.
        QJSValue state = enter.call({QJSValue(), "folio"});
        state = enter.call({state, "omarchy-terminal"});
        state = leave.call({state, "folio"});
        QCOMPARE(state.property("hovered").toString(), QString("omarchy-terminal"));
        QVERIFY(!mayClose.call({state, false}).toBool());
        // The other order ends the same way.
        state = enter.call({QJSValue(), "folio"});
        state = leave.call({state, "folio"});
        state = enter.call({state, "omarchy-terminal"});
        QVERIFY(!mayClose.call({state, false}).toBool());
        // Off the apps and off the previews, they close; on the previews, they stay.
        state = leave.call({state, "omarchy-terminal"});
        QVERIFY(mayClose.call({state, false}).toBool());
        QVERIFY(!mayClose.call({state, true}).toBool());
    }

    void pluginInstallsAndKeepsItselfCurrent() {
        QVERIFY(!Plugin::installed());
        const QStringList bundled = Plugin::bundledFiles();
        QVERIFY(bundled.contains("manifest.json"));
        QVERIFY(bundled.contains("Dock.qml"));
        QVERIFY(bundled.contains("i18n/en.json"));

        bool changed = false;
        QCOMPARE(Plugin::install(&changed), QString());
        QVERIFY(changed);
        QVERIFY(Plugin::installed());
        QVERIFY(Plugin::current());
        const QJsonObject manifest = QJsonDocument::fromJson(readText(Paths::pluginDir() + "/manifest.json").toUtf8()).object();
        QCOMPARE(manifest.value("id").toString(), Plugin::id);
        QCOMPARE(manifest.value("omarchy").toObject().value("clonedFrom").toString(), Plugin::sourceId);
        QCOMPARE(manifest.value("version").toString(), QString(OMAWINDOCK_VERSION));

        // Nothing to do the second time.
        QCOMPARE(Plugin::install(&changed), QString());
        QVERIFY(!changed);

        // An edited file and one an older release left behind are put right.
        QVERIFY(write(Paths::pluginDir() + "/Dock.qml", "broken"));
        QVERIFY(write(Paths::pluginDir() + "/Old.qml", "stale"));
        QVERIFY(!Plugin::current());
        QCOMPARE(Plugin::install(&changed), QString());
        QVERIFY(changed);
        QVERIFY(Plugin::current());
        QVERIFY(!QFileInfo::exists(Paths::pluginDir() + "/Old.qml"));

        QCOMPARE(Plugin::remove(), QString());
        QVERIFY(!Plugin::installed());
    }

    void pluginStringsAreInItsCatalog() {
        // The dock's own strings, read through strings.t() and tn(), are all
        // in its English catalog.
        const QJsonObject catalog = QJsonDocument::fromJson(readText(":/plugin/i18n/en.json").toUtf8()).object();
        static const QRegularExpression call("strings\\.tn?\\(\\\"([^\"]+)\\\"");
        QStringList missing;
        for (const QString &name : Plugin::bundledFiles()) {
            if (!name.endsWith(".qml")) continue;
            for (auto it = call.globalMatch(readText(":/plugin/" + name)); it.hasNext();) {
                const QString key = it.next().captured(1);
                if (!catalog.contains(key)) missing << name + ": " + key;
            }
        }
        QVERIFY2(missing.isEmpty(), qPrintable(missing.join('\n')));
        QVERIFY(catalog.contains("menu.settings"));
    }

    void pluginTakesWhatTheShellHandsIt() {
        // The shell assigns these to a service as it creates it, and a
        // read-only one makes the assignment throw, which leaves the service
        // unregistered: copies pile up on every rescan and die unreferenced.
        const QString dock = readText(":/plugin/Dock.qml");
        for (const QString name : {"omarchyPath", "shell", "manifest", "barWidgetRegistry", "pluginRegistry"}) {
            const QRegularExpression readOnly("readonly\\s+property\\s+\\w+\\s+" + name + "\\b");
            QVERIFY2(!readOnly.match(dock).hasMatch(), qPrintable("Dock.qml declares " + name + " read-only"));
        }
        QVERIFY(dock.contains("property var shell"));
        QVERIFY(dock.contains("property var manifest"));
    }

    void pluginEnabledFollowsShellConfig() {
        QVERIFY(!Plugin::enabled(QJsonObject()));
        QVERIFY(Plugin::enabled(QJsonDocument::fromJson("{\"plugins\":[{\"id\":\"omawindock.dock\"}]}").object()));
        QVERIFY(Plugin::enabled(QJsonDocument::fromJson("{\"plugins\":[\"omawindock.dock\"]}").object()));
        QVERIFY(!Plugin::enabled(QJsonDocument::fromJson("{\"plugins\":[{\"id\":\"omawindock.dock\",\"enabled\":false}]}").object()));
        QVERIFY(!Plugin::enabled(QJsonDocument::fromJson("{\"plugins\":[{\"id\":\"omawindock.dock\"}],\"disabledPlugins\":[\"omawindock.dock\"]}").object()));
    }

    void menuEntryKeepsTheUsersMenu() {
        const QString path = Paths::menuFile();
        QDir().mkpath(QFileInfo(path).absolutePath());
        const QByteArray original = "// My own rows\n{\n  \"items\": {\n    \"mine\": {\"label\": \"Mine\"},\n  }\n}\n";
        QVERIFY(write(path, original));
        QCOMPARE(Plugin::menuEntry(true), QString());
        QVERIFY(Plugin::menuEntryInstalled());
        const QString added = readText(path);
        QVERIFY(added.contains("// My own rows"));
        QVERIFY(added.contains("\"mine\""));
        QVERIFY(added.contains("omarchy-launch-or-focus omawindock"));
        // Adding twice changes nothing; removing gives the file back as it was.
        QCOMPARE(Plugin::menuEntry(true), QString());
        QCOMPARE(readText(path), added);
        QCOMPARE(Plugin::menuEntry(false), QString());
        QCOMPARE(readText(path).toUtf8(), original);
        QVERIFY(!Plugin::menuEntryInstalled());

        // With no file yet, one is made.
        QFile::remove(path);
        QCOMPARE(Plugin::menuEntry(true), QString());
        QVERIFY(Plugin::menuEntryInstalled());
    }

    void setupTurnsTheDockOnAndOff() {
        Setup setup;
        QSignalSpy finished(&setup, &Setup::finished);
        setup.run(Setup::Action::TurnOn);
        QVERIFY(finished.wait(10000));
        QVERIFY2(finished.first().at(0).toBool(), qPrintable(finished.first().at(1).toString()));
        QVERIFY(Plugin::current());
        QVERIFY(Plugin::enabled(Plugin::readShellConfig()));
        QVERIFY(Plugin::menuEntryInstalled());
        const QString calls = readText(m_fake + "/calls.log");
        // The shell is asked to look for the new plugin, and asked again to
        // enable it when it hasn't found it yet. A dock that wasn't running
        // needs no restart.
        QVERIFY(calls.contains("omarchy-shell -q shell rescanPlugins"));
        QCOMPARE(calls.count("omarchy-plugin-enable omawindock.dock"), 2);
        QVERIFY(!calls.contains("omarchy-restart-shell"));

        // A newer dock written over the one running restarts the shell.
        QVERIFY(write(Paths::pluginDir() + "/Dock.qml", "older"));
        finished.clear();
        setup.run(Setup::Action::TurnOn);
        QVERIFY(finished.wait(10000));
        QVERIFY(finished.first().at(0).toBool());
        QVERIFY(readText(m_fake + "/calls.log").contains("omarchy-restart-shell"));

        // Files already new but an older dock still running: restarted too.
        QFile::remove(m_fake + "/calls.log");
        QVERIFY(write(m_fake + "/running", "1.0.0"));
        QVERIFY(Plugin::current());
        finished.clear();
        setup.run(Setup::Action::TurnOn);
        QVERIFY(finished.wait(10000));
        QVERIFY(finished.first().at(0).toBool());
        QVERIFY(readText(m_fake + "/calls.log").contains("omarchy-restart-shell"));
        // And the same release running needs none.
        QFile::remove(m_fake + "/calls.log");
        QVERIFY(write(m_fake + "/running", ""));
        finished.clear();
        setup.run(Setup::Action::TurnOn);
        QVERIFY(finished.wait(10000));
        QVERIFY(!readText(m_fake + "/calls.log").contains("omarchy-restart-shell"));

        finished.clear();
        setup.run(Setup::Action::TurnOff);
        QVERIFY(finished.wait(10000));
        QVERIFY(finished.first().at(0).toBool());
        QVERIFY(!Plugin::enabled(Plugin::readShellConfig()));
        QVERIFY(readText(m_fake + "/calls.log").contains("omarchy-plugin-disable omawindock.dock"));

        finished.clear();
        setup.run(Setup::Action::Uninstall);
        QVERIFY(finished.wait(10000));
        QVERIFY(finished.first().at(0).toBool());
        QVERIFY(!Plugin::installed());
        QVERIFY(!Plugin::menuEntryInstalled());
    }

    void setupSaysWhatFailed() {
        // A shell that refuses: the command's own words come back.
        fakeCommand(m_fake, "omarchy-plugin-enable", "echo 'omarchy-plugin-enable: the shell is not running' >&2; exit 1");
        Setup setup;
        QSignalSpy finished(&setup, &Setup::finished);
        setup.run(Setup::Action::TurnOn);
        QVERIFY(finished.wait(10000));
        QVERIFY(!finished.first().at(0).toBool());
        QVERIFY(finished.first().at(1).toString().contains("the shell is not running"));
        QVERIFY(!setup.running());
    }

    void backendSavesWhatTheDockReads() {
        Backend backend;
        QSignalSpy changed(&backend, &Backend::settingsChanged);
        backend.set("iconSize", 200);
        QCOMPARE(backend.settings().value("iconSize").toInt(), 64);
        backend.set("previews", false);
        backend.set("nonsense", 1);
        QVERIFY(!backend.settings().contains("nonsense"));
        QCOMPARE(changed.count(), 2);
        backend.flush();
        const QJsonObject saved = QJsonDocument::fromJson(readText(Paths::settingsFile()).toUtf8()).object();
        QCOMPARE(saved.value("iconSize").toInt(), 64);
        QCOMPARE(saved.value("previews").toBool(), false);

        // A change made elsewhere, by the command line or by hand, shows.
        Rules rules;
        QVariantMap edited = rules.defaults();
        edited["alignment"] = "start";
        QCOMPARE(SettingsFile::write(edited), QString());
        QTRY_COMPARE(backend.settings().value("alignment").toString(), QString("start"));

        backend.resetDefaults();
        backend.flush();
        QCOMPARE(rules.parse(SettingsFile::read()), rules.defaults());
    }

    void backendSharesOmarchysDockSettings() {
        QVERIFY(write(Paths::shellConfig(), "{\"dock\":{\"position\":\"left\",\"visibility\":\"always\",\"pinned\":[\"folio\"]},\"bar\":{\"position\":\"top\"}}"));
        Backend backend;
        QCOMPARE(backend.position(), QString("left"));
        QCOMPARE(backend.visibility(), QString("always"));
        QCOMPARE(backend.background(), QString("auto"));
        QCOMPARE(backend.barEdge(), QString("top"));
        QCOMPARE(backend.previewApps().size(), 1);
        QCOMPARE(backend.previewApps().first().toMap().value("id").toString(), QString("folio"));
        QTRY_COMPARE(backend.monitors(), QStringList({"DP-1", "HDMI-A-1"}));

        // Changed through `omarchy dock`, and shown at once.
        backend.setDock("visibility", "hidden");
        QCOMPARE(backend.visibility(), QString("hidden"));
        QTRY_VERIFY(readText(m_fake + "/calls.log").contains("omarchy-dock visibility hidden"));
        // Anything else is refused before it reaches Omarchy.
        backend.setDock("visibility", "sometimes");
        backend.setDock("pinned", "x");
        QTest::qWait(100);
        QVERIFY(!readText(m_fake + "/calls.log").contains("sometimes"));
        QVERIFY(!readText(m_fake + "/calls.log").contains("pinned"));
    }

    void backendKnowsWhichDockRuns() {
        Backend backend;
        QTRY_VERIFY(!backend.running());
        QVERIFY(!backend.enabled());
        QVERIFY(!backend.restartNeeded());
        backend.turnOn();
        QVERIFY(backend.busy());
        QTRY_VERIFY_WITH_TIMEOUT(!backend.busy(), 10000);
        QCOMPARE(backend.error(), QString());
        QTRY_VERIFY(backend.enabled());
        QTRY_VERIFY(backend.running());
        QVERIFY(!backend.restartNeeded());

        // Turned on in shell.json but not running: a restart would start it.
        QFile::remove(m_fake + "/running");
        backend.refresh();
        QTRY_VERIFY(backend.restartNeeded());

        backend.turnOff();
        QTRY_VERIFY_WITH_TIMEOUT(!backend.busy(), 10000);
        QTRY_VERIFY(!backend.enabled());
        QVERIFY(!backend.restartNeeded());
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", "{\"Save\": \"Guardar\", \"Open\": \"Abrir\"}"));
        QVERIFY(write(dir.path() + "/pt-BR.json", "{\"Save\": \"Salvar\"}"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", "{\"Save\": \"Gem\"}"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", "{\"%n clips\": {\"one\": \"%n клип\", \"few\": \"%n клипа\", \"many\": \"%n клипов\", \"other\": \"%n клипа\"}}"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void windowLoadsAndAnswersTheKeyboard() {
        // A temp language and theme, so the test never depends on the desktop's.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend backend;

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        // The sample dock draws the settings: the apps button comes and goes.
        auto *sample = item(window->contentItem(), "sampleDock");
        QVERIFY(sample);
        const int withButton = sample->property("count").toInt();
        backend.set("showAppsButton", false);
        QTRY_COMPARE(sample->property("count").toInt(), withButton - 1);

        // A drop-down shows its setting, not whichever option comes first,
        // and follows it when it changes.
        auto *previewSize = item(window->contentItem(), "previewSize");
        QVERIFY(previewSize);
        QCOMPARE(previewSize->property("currentText").toString(), QString("Medium"));
        backend.set("previewSize", "large");
        QTRY_COMPARE(previewSize->property("currentText").toString(), QString("Large"));
        auto *displays = item(window->contentItem(), "displays");
        QVERIFY(displays);
        QTRY_COMPARE(displays->property("count").toInt(), 4);  // all, focused, and each monitor

        // The honeycomb picks the line's color, and its theme button clears
        // the flash color back to the theme's.
        backend.set("indicatorColor", "custom");
        auto *customPicker = window->findChild<QObject *>("customColorPicker");
        QVERIFY(customPicker);
        QVariant cells;
        QMetaObject::invokeMethod(customPicker, "cellCount", Q_RETURN_ARG(QVariant, cells));
        QCOMPARE(cells.toInt(), 127 + 13);
        QMetaObject::invokeMethod(customPicker, "pickCell", Q_ARG(QVariant, 0));
        QTRY_COMPARE(backend.settings().value("customColor").toString(), QString("#FFFFFF"));
        auto *urgentPicker = window->findChild<QObject *>("urgentColorPicker");
        QVERIFY(urgentPicker);
        QMetaObject::invokeMethod(urgentPicker, "pickCell", Q_ARG(QVariant, 130));
        QTRY_VERIFY(!backend.settings().value("urgentColor").toString().isEmpty());

        // A switch shows its setting, and flipping it changes the setting.
        auto *previews = item(window->contentItem(), "previews");
        QVERIFY(previews);
        QVERIFY(previews->property("checked").toBool());
        backend.set("previews", false);
        QTRY_VERIFY(!previews->property("checked").toBool());
        QMetaObject::invokeMethod(previews, "toggle");
        QMetaObject::invokeMethod(previews, "toggled");
        QTRY_VERIFY(backend.settings().value("previews").toBool());
        QVERIFY(previews->property("checked").toBool());

        // The master switch turns OmaWinDock on, through the fake shell.
        auto *state = item(window->contentItem(), "state");
        QVERIFY(state);
        QCOMPARE(state->property("text").toString(), QString("Off"));
        auto *useDock = item(window->contentItem(), "useDock");
        QVERIFY(useDock);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                          useDock->mapToScene(QPointF(useDock->width() / 2, useDock->height() / 2)).toPoint());
        QTRY_VERIFY_WITH_TIMEOUT(backend.enabled() && !backend.busy(), 10000);
        QTRY_COMPARE(state->property("text").toString(), QString("On"));

        auto *help = window->findChild<QObject *>("help");
        QTest::keyClick(window, '?');
        QTRY_VERIFY(help->property("opened").toBool());
        // A Material popup animates out: `opened` drops at once, `visible` after.
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }

private:
    QScopedPointer<QTemporaryDir> m_home;
    QString m_fake;
};

QTEST_MAIN(OmaWinDockTests)
#include "omawindock_tests.moc"
