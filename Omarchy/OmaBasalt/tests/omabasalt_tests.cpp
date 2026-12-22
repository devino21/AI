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
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "theme.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

QString readText(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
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

} // namespace

class OmaBasaltTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void settingsRoundTrip() {
        QTemporaryDir dir;
        Backend b(dir.path());
        QVERIFY(!b.dirty());
        QCOMPARE(b.options["port"].toInt(),8080);
        QCOMPARE(b.options["superwhisper-offload"],QVariant(true));
        b.change("port",8181);
        QVERIFY(b.dirty());
        b.undo();
        QVERIFY(!b.dirty());
        b.redo();
        b.change("top-p",0.9);
        b.change("max-context",16384);
        b.change("open-chat",true);
        QCOMPARE(b.options["access"].toString(),QString("0.0.0.0/0"));
        b.change("access","192.168.68.0/22");
        QCOMPARE(b.options["access"].toString(),QString("192.168.68.0/22"));
        QVERIFY(b.save());
        Backend restored(dir.path());
        QCOMPARE(restored.options,b.options);
        QCOMPARE(restored.options["top-p"].toDouble(),0.9);
        restored.change("port",1);
        QVERIFY(!restored.error.isEmpty());
        QCOMPARE(restored.options["port"].toInt(),8181);
        restored.reset(true);
        QCOMPARE(restored.options["port"].toInt(),8080);
        restored.reset(false);
        QCOMPARE(restored.options,b.options);
        restored.stats={{"state","active"},{"config",b.options}};
        QVERIFY(!restored.pending());
        restored.change("kv","fp16");
        QVERIFY(restored.save());
        QVERIFY(restored.pending());
    }

    void apiKeyIsOptionalAndStaysPrivate() {
        QTemporaryDir dir;
        const auto command = dir.filePath("missing"), key = dir.filePath("api-key"), desk = dir.filePath("desk.json");
        {
            Backend b(dir.path(), command);
            QCOMPARE(b.options["access"].toString(), QString("0.0.0.0/0"));
            QCOMPARE(b.clientKey(), QString());
            for (const QString bad : {"two words", "n\u00f8gle", "line\nbreak"}) {
                b.change("api-key", bad);
                QCOMPARE(b.options["api-key"].toString(), QString());
            }
            QVERIFY(b.save());
            QVERIFY(!QFile::exists(key));
            b.change("api-key", "sesame-1");
            QVERIFY(b.dirty());
            QVERIFY(!QFile::exists(key));
            QVERIFY(b.save());
            QCOMPARE(b.clientKey(), QString("sesame-1"));
        }
        // Only its owner can read the file, and the settings never hold the key.
        QCOMPARE(readText(key), QString("sesame-1\n"));
        QCOMPARE(QFileInfo(key).permissions() & (QFile::ReadGroup | QFile::ReadOther), QFile::Permissions());
        QVERIFY(!readText(desk).contains("sesame"));
        QVERIFY(!readCatalog(desk).contains("api-key"));

        Backend b(dir.path(), command);
        QCOMPARE(b.options["api-key"].toString(), QString("sesame-1"));
        // The defaults let anyone in, so they leave the key where it is.
        b.change("port", 8132);
        b.reset(true);
        QCOMPARE(b.options["port"].toInt(), 8080);
        QCOMPARE(b.options["api-key"].toString(), QString("sesame-1"));
        b.change("api-key", "");
        QVERIFY(QFile::exists(key));
        QVERIFY(b.save());
        QVERIFY(!QFile::exists(key));
        QCOMPARE(b.clientKey(), QString());
    }

    void brokenApiKeyIsReportedAndKept() {
        // The server refuses to start with one of these, and saving another
        // setting must not turn it into a server without a key.
        for (const QByteArray broken : {"", "\n", "two words\n", "\xff\xfe"}) {
            QTemporaryDir dir;
            const auto key = dir.filePath("api-key");
            QVERIFY(write(key, broken));
            Backend b(dir.path(), dir.filePath("missing"));
            QVERIFY(b.error.contains(key));
            b.change("port", 8132);
            QVERIFY(b.save());
            QFile file(key);
            QVERIFY(file.open(QIODevice::ReadOnly));
            QCOMPARE(file.readAll(), broken);
            b.change("api-key", "sesame-2");
            QVERIFY(b.save());
            QCOMPARE(readText(key), QString("sesame-2\n"));
        }
        // In desk.json the server would never see it.
        QTemporaryDir dir;
        QVERIFY(write(dir.filePath("desk.json"), "{\"api-key\":\"sesame\"}"));
        Backend b(dir.path(), dir.filePath("missing"));
        QVERIFY(b.error.contains("api-key"));
        QCOMPARE(b.clientKey(), QString());
    }

    void runningServerKeepsItsKeyUntilRestart() {
        QTemporaryDir dir;
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QByteArray request;
        connect(&server, &QTcpServer::newConnection, this, [&] {
            auto *client = server.nextPendingConnection();
            connect(client, &QTcpSocket::readyRead, client, [&request, client] {
                request += client->readAll();
                if (!request.contains("\r\n\r\n"))
                    return;
                client->write("HTTP/1.1 200 OK\r\nContent-Length: 12\r\nConnection: close\r\n\r\n{\"rate\":1.5}");
                client->disconnectFromHost();
            });
        });
        const auto live = dir.filePath("live.key"), command = dir.filePath("helper");
        QVERIFY(write(live, "first\n"));
        QVERIFY(write(dir.filePath("api-key"), "first\n"));
        // The helper answers inspect the way omabasalt-server does.
        QVERIFY(write(command, "#!/bin/sh\ncat '" + dir.filePath("inspect.json").toUtf8() + "'\n"));
        QVERIFY(QFile::setPermissions(command, QFile::ReadOwner | QFile::ExeOwner));
        Backend b(dir.path(), command);
        auto config = b.options;
        config.remove("api-key");
        QVERIFY(write(dir.filePath("inspect.json"), QJsonDocument(QJsonObject::fromVariantMap(
            {{"state", "active"}, {"ready", true}, {"since", 5}, {"port", server.serverPort()},
             {"config", config}, {"keyFile", live}})).toJson()));
        b.refresh();
        QTRY_COMPARE(b.activity.value("rate").toDouble(), 1.5);
        QVERIFY(request.toLower().contains("authorization: bearer first\r\n"));
        QVERIFY(!b.pending());

        b.change("api-key", "second");
        QVERIFY(b.save());
        QVERIFY(b.pending());
        QCOMPARE(b.clientKey(), QString("first"));
        b.stats["state"] = "inactive";
        QCOMPARE(b.clientKey(), QString("second"));
    }

    void controlFailureIsVisible() {
        QTemporaryDir dir;
        Backend b(dir.path(),dir.filePath("missing"));
        QSignalSpy finished(&b,&Backend::completed);
        b.run("start");
        QTRY_COMPARE(finished.size(),1);
        QVERIFY(!b.error.isEmpty());
        QVERIFY(b.action.isEmpty());
        b.run("invalid");
        QVERIFY(b.action.isEmpty());
    }

    void runtimeInstallPassesOnlyVersion() {
        QTemporaryDir dir;
        auto command = dir.filePath("helper");
        QVERIFY(write(command, "#!/bin/sh\n[ \"$#\" = 2 ] && [ \"$1\" = runtime-install ] && [ \"$2\" = 0.10.0 ]\n"));
        QVERIFY(QFile::setPermissions(command, QFile::ReadOwner | QFile::ExeOwner));
        Backend b(dir.path(), command);
        QSignalSpy finished(&b, &Backend::completed);
        b.run("runtime-install 0.10.0 extra");
        QVERIFY(b.action.isEmpty());
        b.run("runtime-install 0.10.0");
        QTRY_COMPARE(finished.size(), 1);
        QVERIFY(finished.first().at(1).toBool());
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
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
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
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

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

    void gpuMemoryViewEndsPrograms() {
        QTemporaryDir dir;
        const auto here = dir.path().toUtf8();
        // The helper lists vram.json, notes every call and answers a kill with the reply script.
        const auto script = [&](const QString &name, const QByteArray &body) {
            return write(dir.filePath(name), "#!/bin/sh\ncd '" + here + "' || exit 1\n" + body)
                && QFile::setPermissions(dir.filePath(name), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        };
        QVERIFY(script("helper", "echo \"$*\" >> calls\ncase \"$1\" in\nvram) cat vram.json ;;\nvram-kill) . ./reply ;;\n"
                                 "*) echo '{\"state\":\"inactive\",\"installed\":true,\"vram\":12,\"vramTotal\":16}' ;;\nesac\n"));
        QVERIFY(script("journalctl", "exec sleep 60\n"));
        const auto path = qgetenv("PATH");
        qputenv("PATH", here + ":" + path);
        const auto restore = qScopeGuard([&] { qputenv("PATH", path); });
        const auto calls = [&] { return readText(dir.filePath("calls")); };
        const auto list = [&](const QString &file, const QVariantList &rows) {
            return write(dir.filePath(file), QJsonDocument(QJsonObject::fromVariantMap(
                {{"used", 12288}, {"free", 4096}, {"total", 16384}, {"programs", rows}})).toJson());
        };
        const auto row = [](int pid, const QString &name, int memory, const QString &kind) {
            return QVariantMap{{"key", QString("%1:7").arg(pid)}, {"pid", pid}, {"name", name},
                               {"detail", "Window of " + name}, {"memory", memory}, {"kind", kind}};
        };
        const auto whisper = row(300, "superwhisper", 3000, "superwhisper"), desktop = row(600, "Hyprland", 300, "desktop");
        QVERIFY(list("vram.json", {row(4242, "game.exe", 6000, "program"), whisper, desktop}));
        QVERIFY(list("after.json", {whisper, desktop}));

        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend backend(dir.path(), dir.filePath("helper"));
        for (const auto *key : {"", "4242", "4242:", "4242:7;x", "4242:7\n", "-1:7", "--help"}) {
            backend.endProgram(key);
            QVERIFY2(backend.ending.isEmpty(), key);
        }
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
        QVERIFY(window && QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));
        const auto find = [&](const QString &name) { return item(window->contentItem(), name); };
        const auto click = [&](const QString &name) {
            auto *button = find(name);
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                              button->mapToScene(button->boundingRect().center()).toPoint());
        };
        const auto message = [&] { return find("vramMessage")->property("text").toString(); };
        auto *box = window->findChild<QObject *>("vramBox"), *question = window->findChild<QObject *>("killBox");
        QVERIFY(box && question);

        // Nothing reads the list before its view opens.
        QTRY_VERIFY(calls().contains("inspect"));
        QVERIFY(!calls().contains("vram"));
        click("more");
        QTRY_VERIFY(box->property("opened").toBool());
        QTRY_VERIFY(find("end-game.exe") && find("end-superwhisper") && find("end-Hyprland"));
        QVERIFY(find("end-game.exe")->isEnabled() && find("end-superwhisper")->isEnabled());
        QVERIFY(!find("end-Hyprland")->isEnabled());
        QCOMPARE(find("vramFree")->property("text").toString(),
                 QString("%1 of %2 GiB free").arg(QLocale().toString(4.0, 'f', 1), QLocale().toString(16.0, 'f', 1)));

        // Killing asks first, and Escape only takes the question back.
        QSignalSpy ended(&backend, &Backend::programEnded);
        click("end-game.exe");
        QTRY_VERIFY(question->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!question->property("visible").toBool());
        QVERIFY(box->property("opened").toBool() && !calls().contains("vram-kill"));
        QVERIFY(write(dir.filePath("reply"), "sleep 0.3\ncp after.json vram.json\necho 'game.exe closed.'\n"));
        click("end-game.exe");
        QTRY_VERIFY(question->property("opened").toBool());
        click("confirmKill");
        QTRY_COMPARE(backend.ending, QString("4242:7"));
        // One at a time, and the server's own buttons don't notice.
        QTRY_VERIFY(!find("end-superwhisper")->isEnabled());
        QVERIFY(backend.action.isEmpty() && !window->property("busy").toBool());
        QTRY_COMPARE(ended.size(), 1);
        QCOMPARE(ended.first().mid(0, 2), (QVariantList{"4242:7", true}));
        QVERIFY(calls().contains("\nvram-kill 4242:7\n"));
        QTRY_VERIFY(!find("end-game.exe"));
        QCOMPARE(message(), QString("game.exe closed."));
        // The keyboard is back in the view, and Escape leaves the settings behind it open.
        QTRY_VERIFY(!question->property("visible").toBool());
        window->setProperty("configuring", true);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!box->property("visible").toBool());
        QVERIFY(window->property("configuring").toBool());

        // Superwhisper only unloads, so nothing is lost and nothing is asked. A problem shows in the view.
        QVERIFY(write(dir.filePath("reply"), "echo 'Error: busy'\nexit 1\n"));
        QTest::keyClick(window, Qt::Key_G, Qt::ControlModifier);
        QTRY_VERIFY(box->property("opened").toBool() && find("end-superwhisper")->isEnabled());
        QVERIFY(message().startsWith("The server takes"));
        click("end-superwhisper");
        QTRY_COMPARE(ended.size(), 2);
        QCOMPARE(ended.last(), (QVariantList{"300:7", false, "Error: busy"}));
        QVERIFY(!question->property("visible").toBool() && box->property("failed").toBool());
        QCOMPARE(message(), QString("Error: busy"));

        // A closed view reads nothing more, and an unreadable list says so.
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!box->property("visible").toBool());
        QTest::qWait(150);
        const auto reads = calls().count("vram --json");
        backend.refresh();
        QTest::qWait(150);
        QCOMPARE(calls().count("vram --json"), reads);
        QVERIFY(QFile::remove(dir.filePath("vram.json")));
        QTest::keyClick(window, Qt::Key_G, Qt::ControlModifier);
        QTRY_VERIFY(message().contains("vram.json"));
        QVERIFY(!find("end-superwhisper"));
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }

    void windowLoadsAndAnswersTheKeyboard() {
        // A temp language and theme, so the test never depends on the desktop's.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend backend(dir.path(),dir.filePath("missing"));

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
        QCOMPARE(window->title(), QStringLiteral("OmaBasalt"));
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        auto *power = item(window->contentItem(),"power");
        QVERIFY(power);
        QCOMPARE(power->property("text").toString(),QString("Start server"));
        backend.stats={{"state","inactive"},{"runtime","0.7.3"},{"target","0.8.0"},
                       {"versions",QStringList{"0.8.0","0.7.3"}},{"runtimeReady",true},{"pack","sc117"},
                       {"packs",QStringList{"sc117","obliteratus"}},{"runtimes",QStringList{"0.7.3"}}};
        emit backend.updated();
        QTest::keyClick(window,Qt::Key_4,Qt::ControlModifier);
        QTRY_COMPARE(window->property("section").toInt(),3);
        auto *upgrade = item(window->contentItem(),"upgradeRuntime");
        auto *rollback = item(window->contentItem(),"rollbackRuntime");
        auto *other = item(window->contentItem(),"pack-obliteratus");
        QVERIFY(upgrade && rollback && other);
        QTRY_VERIFY(upgrade->isVisible() && upgrade->isEnabled() && other->isEnabled());
        QVERIFY(!rollback->isVisible());
        auto *clean = item(window->contentItem(),"cleanRuntimes");
        QVERIFY(clean && clean->isVisible() && !clean->isEnabled());
        auto *versions = item(window->contentItem(),"runtimeVersion");
        QVERIFY(versions && item(window->contentItem(),"releaseNotes"));
        QTRY_COMPARE(versions->property("currentText").toString(),QString("0.8.0"));
        QCOMPARE(upgrade->property("text").toString(),QString("Install 0.8.0"));
        versions->forceActiveFocus();
        QTest::keyClick(window,Qt::Key_Down);
        QTRY_COMPARE(versions->property("currentText").toString(),QString("0.7.3"));
        QTRY_VERIFY(!upgrade->isEnabled());
        backend.stats["previous"]="0.7.3";
        backend.stats["runtime"]="0.8.0";
        backend.stats["state"]="active";
        emit backend.updated();
        QTRY_VERIFY(rollback->isVisible() && !rollback->isEnabled() && !other->isEnabled());
        // Cleaning up works while the server runs, and asks first.
        backend.stats["unused"]=QStringList{"0.10.0","0.7.3"};
        emit backend.updated();
        QTRY_VERIFY(clean->isEnabled());
        const auto click = [&](QQuickItem *button) {
            QTest::mouseClick(window,Qt::LeftButton,Qt::NoModifier,
                              button->mapToScene(button->boundingRect().center()).toPoint());
        };
        QSignalSpy finished(&backend,&Backend::completed);
        auto *cleanBox = window->findChild<QObject *>("cleanBox");
        click(clean);
        QTRY_VERIFY(cleanBox && cleanBox->property("opened").toBool());
        QTest::keyClick(window,Qt::Key_Escape);
        QTRY_VERIFY(!cleanBox->property("visible").toBool());
        QVERIFY(window->property("configuring").toBool() && finished.isEmpty());
        click(clean);
        QTRY_VERIFY(cleanBox->property("opened").toBool());
        auto *confirm = item(window->contentItem(),"confirmClean");
        QVERIFY(confirm);
        click(confirm);
        QTRY_COMPARE(finished.size(),1);
        QCOMPARE(finished.first().first().toString(),QString("runtime-clean"));
        QTRY_VERIFY(!cleanBox->property("visible").toBool());
        backend.dismiss();
        QTest::keyClick(window,Qt::Key_Escape);
        QTRY_VERIFY(!window->property("configuring").toBool());
        backend.stats={{"state","active"},{"ready",true},{"now",100},{"since",80}};
        emit backend.updated();
        QTRY_COMPARE(power->property("text").toString(),QString("Stop server"));
        backend.activity={{"rate",123.4},{"clients",QVariantList{QVariantMap{{"source","192.168.68.8"}}}}};
        emit backend.activityChanged();
        auto *client = item(window->contentItem(),"clientName");
        auto *rate = item(window->contentItem(),"tokenRate");
        QVERIFY(client && rate);
        QTRY_COMPARE(client->property("text").toString(),QString("192.168.68.8"));
        QTRY_COMPARE(rate->property("text").toString(),QLocale().toString(123.4,'f',1));
        QVariantMap row{{"source","192.168.68.8"},{"peer","192.168.68.8"},{"decode_tok_s",87.3},{"time",12345},{"path","/v1/completions"}};
        backend.activity={{"clients",QVariantList{}},{"requests",QVariantList{row}}};
        emit backend.activityChanged();
        QTRY_COMPARE(client->property("text").toString(),QString("192.168.68.8"));
        backend.hostNames["192.168.68.8"]="test.my.lan";
        emit backend.namesChanged();
        QTRY_COMPARE(client->property("text").toString(),QString("test.my.lan  ·  192.168.68.8"));
        QTRY_COMPARE(rate->property("text").toString(),QLocale().toString(0.0,'f',1));
        auto *history = window->findChild<QObject *>("historyBox");
        QVERIFY(history);
        QTest::keyClick(window,Qt::Key_M,Qt::ControlModifier);
        QTRY_VERIFY(history->property("opened").toBool());
        QTest::keyClick(window,Qt::Key_Escape);
        QTRY_VERIFY(!history->property("visible").toBool());
        backend.activity.clear();
        emit backend.activityChanged();
        backend.stats={{"state","inactive"},{"installed",true}};
        emit backend.updated();
        QTest::keyClick(window,Qt::Key_3,Qt::ControlModifier);
        QTRY_COMPARE(window->property("section").toInt(),2);
        auto *port=item(window->contentItem(),"port-input");
        QVERIFY(port);
        port->forceActiveFocus();
        QTest::keyClick(window,Qt::Key_A,Qt::ControlModifier);
        for (int k : {8,1,3,2}) QTest::keyClick(window,Qt::Key(Qt::Key_0+k));
        QTRY_COMPARE(backend.options["port"].toInt(),8132);
        // Offload is on until someone turns it off, and the overview says what a start will do.
        auto *offload=item(window->contentItem(),"superwhisper-offload-switch");
        auto *dictation=item(window->contentItem(),"dictation");
        QVERIFY(offload && dictation && offload->isVisible() && offload->property("checked").toBool());
        QCOMPARE(dictation->property("note").toString(),QString("Uses Cloud while running"));
        click(offload);
        QTRY_COMPARE(backend.options["superwhisper-offload"],QVariant(false));
        QCOMPARE(dictation->property("note").toString(),QString("Unchanged while running"));
        backend.undo();
        QTRY_VERIFY(offload->property("checked").toBool());
        backend.redo();
        QTRY_VERIFY(!offload->property("checked").toBool());
        auto *access=item(window->contentItem(),"access-choice");
        auto *key=item(window->contentItem(),"apiKey");
        auto *copyKey=item(window->contentItem(),"copyKey");
        QVERIFY(access && key && copyKey);
        QCOMPARE(access->property("displayText").toString(),QString("0.0.0.0 · Anyone"));
        QVERIFY(key->isVisible() && !copyKey->isVisible());
        QCOMPARE(key->property("echoMode").toInt(),2);
        key->forceActiveFocus();
        for (const char c : QByteArray("open sesame")) QTest::keyClick(window,c);
        QCOMPARE(key->property("fits").toBool(),false);
        QCOMPARE(backend.options["api-key"].toString(),QString("open"));
        QTest::keyClick(window,Qt::Key_A,Qt::ControlModifier);
        for (const char c : QByteArray("sesame")) QTest::keyClick(window,c);
        QTRY_COMPARE(backend.options["api-key"].toString(),QString("sesame"));
        QTest::keyClick(window,Qt::Key_S,Qt::ControlModifier);
        QTRY_VERIFY(!window->property("configuring").toBool());
        QCOMPARE(readCatalog(dir.filePath("desk.json")).value("port").toInt(),8132);
        QCOMPARE(readCatalog(dir.filePath("desk.json")).value("superwhisper-offload"),QJsonValue(false));
        // A running session keeps the choice it started with.
        backend.stats["offload"]=true;
        emit backend.updated();
        QTRY_COMPARE(dictation->property("note").toString(),QString("Uses Cloud while running"));
        QCOMPARE(readText(dir.filePath("api-key")),QString("sesame\n"));
        QTRY_VERIFY(copyKey->isVisible());
        auto *log=item(window->contentItem(),"log");
        QVERIFY(log);
        auto before=log->property("count").toInt();
        for (int n=0;n<90;n++) emit backend.line("11:00:00",QString("sample %1").arg(n));
        QCOMPARE(log->property("count").toInt(),before+90);
        QTRY_VERIFY(log->property("contentHeight").toReal()>log->height());
        QTRY_VERIFY(log->property("contentY").toReal()>0);
        auto *follow = item(window->contentItem(),"follow");
        QVERIFY(follow);
        QTest::mouseClick(window, Qt::LeftButton,Qt::NoModifier,
                          follow->mapToScene(follow->boundingRect().center()).toPoint());
        QTRY_VERIFY(!window->property("follow").toBool());
        QMetaObject::invokeMethod(log,"positionViewAtBeginning");
        QTest::qWait(100);
        auto startY=log->property("contentY").toReal();
        emit backend.line("11:01:00","New data");
        QTest::qWait(120);
        QCOMPARE(log->property("contentY").toReal(),startY);
        QTest::keyClick(window,Qt::Key_F,Qt::ControlModifier);
        QTest::keyClick(window,Qt::Key_8);
        QTest::keyClick(window,Qt::Key_9);
        QTRY_COMPARE(log->property("count").toInt(),1);
        QTest::keyClick(window,Qt::Key_L,Qt::ControlModifier);
        QTRY_VERIFY(window->property("bigLog").toBool());

        auto *help = window->findChild<QObject *>("help");
        QTest::keyClick(window, Qt::Key_F1);
        QTRY_VERIFY(help->property("opened").toBool());
        // A Material popup animates out: `opened` drops at once, `visible` after.
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        backend.stats={{"state","active"},{"ready",true},{"now",100},{"since",80}};
        emit backend.updated();
        window->close();
        auto *closeBox=window->findChild<QObject *>("exitBox");
        QVERIFY(closeBox);
        QTRY_VERIFY(closeBox->property("opened").toBool());
        QTest::keyClick(window,Qt::Key_Escape);
        QTRY_VERIFY(!closeBox->property("visible").toBool());
        QVERIFY(window->isVisible());

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(OmaBasaltTests)
#include "omabasalt_tests.moc"
