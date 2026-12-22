#include "backend.h"
#include "restart.h"
#include "browsericons.h"
#include "theme.h"
#include "translator.h"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSslKey>
#include <QSslSocket>
#include <QTcpServer>
#include <QtTest>
#include <sqlite3.h>
#include "walkthrough.h"

namespace {
class Device : public QTcpServer {
public:
    QSslCertificate certificate;
    QSslKey key;
    int connections = 0;
    void incomingConnection(qintptr fd) override {
        ++connections;
        auto socket = new QSslSocket(this);
        socket->setSocketDescriptor(fd);
        socket->setLocalCertificate(certificate);
        socket->setPrivateKey(key);
        connect(socket, &QSslSocket::disconnected, socket, &QObject::deleteLater);
        socket->startServerEncryption();
    }
};

QQuickItem *lookup(QQuickItem *parent, const QString &name) {
    if (parent->objectName() == name)
        return parent;
    for (auto *child : parent->childItems())
        if (auto *found = lookup(child, name))
            return found;
    return nullptr;
}
}

class Workflow : public QObject {
    Q_OBJECT
private slots:
    void installAndRemove() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const auto config = temp.filePath("config");
        const auto profile = config + "/chromium/Default";
        QVERIFY(QDir().mkpath(profile));
        QVERIFY(QFile::link("/usr/bin/true", temp.filePath("chromium")));
        // Only fixture browsers are discoverable, regardless of host packages.
        for (const auto *command : {"python3", "openssl", "cat", "touch", "sleep", "dirname"})
            QVERIFY(QFile::link(QStandardPaths::findExecutable(command), temp.filePath(command)));
        qputenv("PATH", temp.path().toLocal8Bit());
        const QString dbFile = profile + "/ServerCertificate";
        sqlite3 *db = nullptr;
        QCOMPARE(sqlite3_open(QFile::encodeName(dbFile), &db), SQLITE_OK);
        QCOMPARE(sqlite3_exec(db, "CREATE TABLE meta(key LONGVARCHAR NOT NULL UNIQUE PRIMARY KEY, value LONGVARCHAR);"
            "INSERT INTO meta VALUES('version','1'),('last_compatible_version','1');"
            "CREATE TABLE certificates(sha256hash_hex TEXT PRIMARY KEY,der_cert BLOB NOT NULL,trust_settings BLOB NOT NULL);",
            nullptr, nullptr, nullptr), SQLITE_OK);
        sqlite3_close(db);

        const QString demo = qEnvironmentVariable("OMACERT_DEMO_DIR");
        QVERIFY(QFile::link("/usr/bin/true", temp.filePath("ladybird")));
        if (!demo.isEmpty()) {
            for (const auto *name : {"brave", "google-chrome"})
                QVERIFY(QFile::link("/usr/bin/true", temp.filePath(name)));
            for (const auto *folder : {"BraveSoftware/Brave-Browser", "google-chrome"}) {
                const auto path = config + "/" + folder + "/Default";
                QVERIFY(QDir().mkpath(path));
                QVERIFY(QFile::copy(dbFile, path + "/ServerCertificate"));
            }
        }

        QProcess openssl;
        openssl.setWorkingDirectory(temp.path());
        openssl.start("openssl", {"req","-x509","-newkey","rsa:2048","-nodes","-keyout","key.pem","-out","server.pem",
            "-days",demo.isEmpty() ? "5" : "90","-subj","/CN=nas.home.arpa","-addext","subjectAltName=IP:127.0.0.1,DNS:nas.home.arpa,DNS:localhost",
            "-addext","basicConstraints=CA:FALSE"});
        QVERIFY(openssl.waitForFinished());
        QCOMPARE(openssl.exitCode(), 0);
        QFile key(temp.filePath("key.pem")), pem(temp.filePath("server.pem"));
        QVERIFY(key.open(QIODevice::ReadOnly) && pem.open(QIODevice::ReadOnly));
        Device device;
        device.key = QSslKey(&key,QSsl::Rsa);
        device.certificate = QSslCertificate(&pem);
        if (demo.isEmpty() || !device.listen(QHostAddress::LocalHost,8443))
            QVERIFY(device.listen(QHostAddress::LocalHost,0));
        const QString url = QString("https://127.0.0.1:%1").arg(device.serverPort());

        // Use a separate process because POSIX locks are process-scoped.
        // Keep the stale marker present through the whole install and removal.
        QFile marker(config + "/chromium/SingletonSocket");
        QVERIFY(marker.open(QIODevice::WriteOnly));
        marker.close();
        QProcess holder;
        auto acquire = [&](const QString &program = "python3") {
            holder.start(program, {"-c", "import fcntl, sys\n"
                "f = open(sys.argv[1], 'r+b')\n"
                "fcntl.lockf(f, fcntl.LOCK_SH, 510, 1073741826)\n"
                "print('locked', flush=True)\n"
                "sys.stdin.readline()\n", dbFile});
            QVERIFY(holder.waitForReadyRead(3000));
            QCOMPARE(holder.readLine().trimmed(), QByteArray("locked"));
        };
        auto release = [&] {
            holder.closeWriteChannel();
            QVERIFY(holder.waitForFinished(3000));
        };
        if (demo.isEmpty()) {
            for (const auto *name : {"firefox", "zen-browser"})
                QVERIFY(QFile::link("/usr/bin/true", temp.filePath(name)));
            acquire();
        }

        QQuickStyle::setStyle("Material");
        Translator translator(temp.filePath("language"));
        QCoreApplication::installTranslator(&translator);
        const Stores stores(config,config,config);
        const Prewarm fake{temp.filePath("systemctl"), temp.filePath("hyprctl")};
        auto put = [](const QString &fileName, const QByteArray &data) {
            QFile file(fileName);
            QVERIFY(file.open(QIODevice::WriteOnly));
            QCOMPARE(file.write(data), data.size());
            QVERIFY(file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        };
        put(fake.systemctl, "#!/bin/bash\n"
            "cd \"${0%/*}\"\n"
            "case \"$*\" in\n"
            "    \"--user show omarchy-browser-prewarm.service --property=MainPID --value\") cat owner ;;\n"
            "    \"--user stop omarchy-browser-prewarm.service\")\n"
            "        touch requested\n"
            "        for i in {1..100}; do\n"
            "            if [[ -e released ]]; then exit 0; fi\n"
            "            sleep 0.02\n"
            "        done\n"
            "        exit 1 ;;\n"
            "    *) exit 1 ;;\n"
            "esac\n");
        put(fake.hyprctl, "#!/bin/bash\ncd \"${0%/*}\"\ncat windows\n");
        put(temp.filePath("owner"), "0");
        QString rounding;
        if (!demo.isEmpty()) {
            rounding = temp.filePath("rounding");
            put(rounding, "#!/bin/bash\necho '{\"int\":16}'\n");
            QVERIFY(QDir().mkpath(config + "/theme"));
            put(config + "/theme/colors.toml",
                "background=#262335\nforeground=#faf8ff\naccent=#ff7edb\ngreen=#72f1b8\nred=#ff7b95\n");
        }
        Theme theme(config, nullptr, rounding);
        Alerts alerts{temp.filePath("timer"), temp.filePath("omarchy")};
        put(alerts.systemctl, "#!/bin/bash\ncd \"$(dirname \"$0\")\"\necho \"$*\" >> calls\n");
        put(alerts.omarchy, "#!/bin/bash\ncd \"$(dirname \"$0\")\"\necho \"$*\" >> sent\n");
        const auto downloads = temp.filePath("Downloads");
        Backend backend({}, stores, fake, alerts, downloads);
        QStringList warnings;
        QQmlApplicationEngine engine;
        engine.addImageProvider("browser", new BrowserIcons);
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &e : errors)
                warnings << e.toString();
        });
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));
        auto find = [window](const QString &name) { return lookup(window->contentItem(), name); };
        auto click = [&](const QString &name) {
            auto *control = find(name);
            QVERIFY2(control && control->isVisible() && control->isEnabled(), qPrintable(name));
            const QPoint pos = control->mapToScene(control->boundingRect().center()).toPoint();
            QVERIFY2(QRect(QPoint(),window->size()).contains(pos), qPrintable(name));
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, pos);
        };
        const auto snapshot = [&](QString name) {
            const QString dir = qEnvironmentVariable("OMACERT_TEST_SHOTS");
            if (!dir.isEmpty())
                window->grabWindow().save(dir+"/"+name+".png");
        };
        QTRY_VERIFY(backend.operation().isEmpty());
        QVERIFY(find("source"));
        if (!demo.isEmpty()) {
            // Use a loopback TLS server and independent access to its local
            // certificate. No profile, service or device on the host is used.
            window->resize(1060, 784);
            const QString address = QString("https://localhost:%1").arg(device.serverPort());
            const QString hash = QString::fromLatin1(device.certificate.digest(QCryptographicHash::Sha256).toHex());
            Walkthrough film(window, demo);
            film.chapter(1, "Fetch the device’s HTTPS certificate");
            film.hold(10);
            film.point(find("source"), .17);
            for (int i = 1; i <= address.size(); ++i) {
                find("source")->setProperty("text", address.left(i));
                film.hold(1, 15);
            }
            film.hold(6);
            film.point(find("fetch"));
            QTRY_VERIFY_WITH_TIMEOUT(backend.operation().isEmpty(), 13000);
            QCOMPARE(backend.details()["sha256"].toString(), hash);
            QVERIFY(backend.details()["problem"].toString().isEmpty());
            film.hold(20);

            // Manual export is a separate path. It uses the same preview but
            // never writes a browser rule or makes another TLS connection.
            const int fetched = device.connections;
            const QString manualDir = demo + "/manual";
            QVERIFY(QDir().mkpath(manualDir));
            Walkthrough manual(window, manualDir, 4);
            manual.chapter(1, "Open the browser’s instructions after fetching");
            manual.hold(22);
            manual.point(find("target-ladybird"), .85);
            QTRY_VERIFY(find("guideDownload") && find("guideDownload")->isVisible());
            manual.chapter(2, "Read the guide and select Download certificate");
            manual.hold(35, 310);
            manual.point(find("guideDownload"));
            QTRY_VERIFY(find("format-pem") && find("format-pem")->isVisible());
            // The dialog opens under the old button. Clear that hover so it
            // does not point at an unrelated file format.
            const QPoint outsideFormats(window->width() - 30, window->height() - 30);
            QTest::mouseMove(window, outsideFormats);
            manual.chapter(3, "Select PEM to save a text copy");
            manual.hold(27, 310);
            QSignalSpy saved(&backend, &Backend::downloadFinished);
            manual.point(find("format-pem"), .93);
            QTRY_COMPARE(saved.size(), 1);
            const auto result = saved.takeFirst();
            QVERIFY2(result[1].toString().isEmpty(), qPrintable(result[1].toString()));
            QFile exported(result[0].toString());
            QCOMPARE(QFileInfo(exported).absolutePath(), downloads);
            QVERIFY(exported.open(QIODevice::ReadOnly));
            QCOMPARE(exported.readAll(), device.certificate.toPem());
            QCOMPARE(device.connections, fetched);
            QVERIFY(backend.records().isEmpty());
            QTest::mouseMove(window, outsideFormats);
            manual.chapter(4, "PEM saved to Downloads. Browser trust is unchanged.");
            manual.showPointer = false;
            manual.hold(43);
            click("closeDownloads");
            QTRY_VERIFY(!find("format-pem") || !find("format-pem")->isVisible());

            film.chapter(2, "Select a browser profile and review the certificate");
            film.hold(9, 310);
            film.point(find("target-chromium"), .95);
            film.hold(13);
            film.preview();
            film.point(find("review"));
            QTRY_VERIFY(find("verified") && find("verified")->isVisible());
            QVERIFY(!find("install")->isEnabled());
            film.chapter(3, "Compare the full fingerprint with the device console");
            film.deviceHash = hash;
            film.hold(65, 300);
            film.point(find("verified"), .024);
            QTRY_VERIFY(find("install")->isEnabled());
            film.deviceHash.clear();
            film.chapter(4, "Install only if both fingerprints match");
            film.hold(13);
            film.point(find("install"));
            QTRY_VERIFY(backend.operation().isEmpty());
            QCOMPARE(backend.records().size(), 1);
            film.hold(23, 350);
            film.chapter(5, "Check the device and the saved browser rule");
            film.hold(6);
            film.point(find("tab1"));
            QTRY_VERIFY(backend.operation().isEmpty());
            film.hold(12);
            film.point(find("checkAll"));
            QTRY_VERIFY(backend.operation().isEmpty());
            QCOMPARE(backend.records().first().toMap()["server"].toString(), "match");
            QCOMPARE(backend.records().first().toMap()["store"].toString(), "present");
            film.hold(23);
            film.dashboard();
            film.point(find("details0"));
            QTRY_VERIFY(find("downloadSaved0") && find("downloadSaved0")->isVisible());
            film.hold(22);
            film.chapter(6, "Remove trust when you retire the device");
            film.hold(6);
            film.point(find("remove0"));
            QTRY_VERIFY(find("confirmRemove") && find("confirmRemove")->isVisible());
            film.hold(18, 300);
            film.point(find("confirmRemove"));
            QTRY_VERIFY(backend.operation().isEmpty());
            QVERIFY(backend.records().isEmpty());
            QVERIFY2(backend.error().isEmpty(), qPrintable(backend.error()));
            film.showPointer = false;
            film.hold(24, 300);
            QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
            return;
        }
        QVERIFY(!find("download")->isVisible());
        for (const QString &id : QStringList{"firefox", "zen"}) {
            click("target-" + id);
            QTRY_VERIFY(find("guideLink1") && find("guideLink1")->isVisible());
            QCOMPARE(find("guideLink1")->property("tip").toString(),
                     "https://support.mozilla.org/en-US/kb/setting-certificate-authorities-firefox");
            QTest::keyClick(window, Qt::Key_Escape);
            QTRY_VERIFY(!find("guideDownload") || !find("guideDownload")->isVisible());
        }
        click("target-ladybird");
        QTRY_VERIFY(find("guideLink0") && find("guideLink0")->isVisible());
        QCOMPARE(find("guideLink0")->property("tip").toString(), "https://github.com/LadybirdBrowser/ladybird/issues/18819");
        QVERIFY(!find("review")->property("glow").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!find("guideDownload") || !find("guideDownload")->isVisible());
        QVERIFY(!window->property("restartBrowsers").toBool());
        QVERIFY(!find("review")->property("glow").toBool());
        click("target-chromium");
        QVERIFY(find("review")->property("glow").toBool());
        QVERIFY(!find("review")->isEnabled());
        click("target-chromium");
        QVERIFY(!find("review")->property("glow").toBool());
        find("source")->setProperty("text", url);
        click("fetch");
        QTRY_VERIFY_WITH_TIMEOUT(backend.operation().isEmpty(), 13000);
        QVERIFY2(!backend.details().isEmpty(), qPrintable(backend.error()));
        QCOMPARE(backend.details()["sha256"].toString(), QString::fromLatin1(device.certificate.digest(QCryptographicHash::Sha256).toHex()));
        QVERIFY(!find("review")->isEnabled());
        const int fetchCount = device.connections;
        click("target-ladybird");
        QTRY_VERIFY(find("guideDownload") && find("guideDownload")->isVisible());
        QTest::qWait(250);
        snapshot("guide");
        click("guideDownload");
        QTRY_VERIFY(find("format-pem") && find("format-pem")->isVisible());
        QTest::qWait(250);
        snapshot("downloads");
        QSignalSpy downloaded(&backend, &Backend::downloadFinished);
        for (const QString &format : QStringList{"pem","crt","der","cer","p7b","pem"}) {
            click("format-" + format);
            QTRY_COMPARE(downloaded.size(), 1);
            const auto result = downloaded.takeFirst();
            QVERIFY2(result[1].toString().isEmpty(), qPrintable(result[1].toString()));
            const auto path = result[0].toString();
            QCOMPARE(QFileInfo(path).absolutePath(), downloads);
            QCOMPARE(QFileInfo(path).suffix(), format);
            QFile exported(path);
            QVERIFY(exported.open(QIODevice::ReadOnly));
            if (format == "p7b") {
                openssl.start("openssl", {"pkcs7", "-inform", "DER", "-in", path, "-print_certs"});
                QVERIFY(openssl.waitForFinished());
                QCOMPARE(openssl.exitCode(), 0);
                QCOMPARE(QSslCertificate::fromData(openssl.readAllStandardOutput()), QList<QSslCertificate>{device.certificate});
            } else {
                QCOMPARE(exported.readAll(), format == "pem" || format == "crt" ? device.certificate.toPem() : device.certificate.toDer());
            }
            QTest::qWait(80);
        }
        QCOMPARE(QDir(downloads).entryList(QDir::Files).size(), 6);
        QCOMPARE(device.connections, fetchCount);
        QVERIFY(backend.records().isEmpty());
        snapshot("downloaded");
        click("closeDownloads");
        QTRY_VERIFY(!find("format-pem") || !find("format-pem")->isVisible());
        backend.download("wrong", {}, "pem");
        QTRY_COMPARE(downloaded.size(), 1);
        QVERIFY(!downloaded.takeFirst()[1].toString().isEmpty());
        backend.download(backend.details()["sha256"].toString(), {}, "../unsafe");
        QTRY_COMPARE(downloaded.size(), 1);
        QVERIFY(!downloaded.takeFirst()[1].toString().isEmpty());
        QCOMPARE(QDir(downloads).entryList(QDir::Files).size(), 6);
        auto status = [&] {
            auto *label = find("status-chromium");
            return label ? label->property("text").toString() : QString();
        };
        QTRY_COMPARE(status(), QString("In use · PID %1").arg(holder.processId()));
        click("target-chromium");
        QVERIFY(find("review")->isEnabled());
        QVERIFY(find("review")->property("glow").toBool());
        click("review");
        QTRY_VERIFY(find("verified") && find("verified")->isVisible());
        QTest::qWait(250);
        click("verified");
        QVERIFY(!find("install")->isEnabled());
        click("confirmRestart");
        QVERIFY(find("install")->isEnabled());
        QVERIFY(find("restartWarning")->property("text").toString().contains("Chromium"));

        // If a different process could be affected, require a fresh review.
        release();
        QTRY_COMPARE(status(), QString("Ready"));
        QVERIFY(!find("install")->isEnabled());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!find("verified") || !find("verified")->isVisible());
        click("restartBrowsers");
        QVERIFY(!window->property("restartBrowsers").toBool());
        QTRY_VERIFY(find("review")->isEnabled());
        QVERIFY(find("target-chromium")->property("picked").toBool());

        // Reopen the profile without creating or deleting any browser markers.
        // Both explicit refresh paths must read a new snapshot.
        acquire();
        click("refreshBrowsers");
        QTRY_COMPARE(status(), QString("In use · PID %1").arg(holder.processId()));
        QVERIFY(find("review")->isEnabled());
        // An unrelated process holding the database must never be stopped.
        const auto target = stores.target("chromium").details();
        QVERIFY_THROWS_EXCEPTION(Problem, Restart::stop(stores, fake, target));
        QVERIFY(holder.state() == QProcess::Running);
        release();
        QTest::keyClick(window, Qt::Key_R, Qt::ControlModifier);
        QTRY_COMPARE(status(), QString("Ready"));
        QTRY_VERIFY(find("review")->isEnabled());
        QVERIFY(marker.exists());

        // Mimic Omarchy keeping a windowless browser alive. These executables
        // live under the disposable profile and can only write a test marker.
        acquire();
        const int owner = holder.processId();
        put(temp.filePath("owner"), QByteArray::number(owner));
        put(temp.filePath("windows"), "invalid");
        QCOMPARE(fake.backgroundOwner(), 0);
        QVERIFY_THROWS_EXCEPTION(Problem, fake.pause(stores, "chromium", owner));
        put(temp.filePath("windows"), "[{\"pid\":" + QByteArray::number(owner) + "}]");
        QVERIFY_THROWS_EXCEPTION(Problem, fake.pause(stores, "chromium", owner));
        QCOMPARE(fake.backgroundOwner(), 0);
        backend.refresh();
        QTRY_VERIFY(backend.operation().isEmpty());
        QCOMPARE(status(), QString("In use · PID %1").arg(owner));
        QVERIFY(!find("pauseBrowser")->isVisible());
        put(temp.filePath("windows"), "[]");
        put(temp.filePath("owner"), QByteArray::number(owner + 1));
        QVERIFY_THROWS_EXCEPTION(Problem, fake.pause(stores, "chromium", owner));
        put(temp.filePath("owner"), QByteArray::number(owner));
        QVERIFY_THROWS_EXCEPTION(Problem, fake.pause(stores, "chromium", owner + 1));
        QVERIFY(!QFile::exists(temp.filePath("requested")));
        backend.refresh();
        QTRY_COMPARE(status(), QString("Running in background"));
        // ProfileWatch can start a second refresh after the status changes.
        // The profile button stays disabled until that refresh finishes.
        QTRY_VERIFY(backend.operation().isEmpty());
        click("target-chromium");
        QVERIFY(!find("pauseBrowser")->isVisible());
        click("target-chromium");
        QTRY_VERIFY(find("pauseBrowser")->isVisible());
        QCOMPARE(find("pauseBrowser")->property("text").toString(), "Quit background browser");
        QTest::qWait(150);
        snapshot("prewarm");
        click("pauseBrowser");
        QTRY_VERIFY(find("confirmPause") && find("confirmPause")->isVisible());
        QTest::qWait(240);
        QCOMPARE(find("confirmPause")->property("text").toString(), "Quit Chromium");
        snapshot("prewarm-dialog");
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!find("confirmPause") || !find("confirmPause")->isVisible());
        QVERIFY(!QFile::exists(temp.filePath("requested")));
        click("pauseBrowser");
        QTRY_VERIFY(find("confirmPause") && find("confirmPause")->isVisible());
        QTest::qWait(240);
        click("confirmPause");
        QTRY_VERIFY(QFile::exists(temp.filePath("requested")));
        release();
        put(temp.filePath("released"), "yes");
        put(temp.filePath("owner"), "0");
        QTRY_COMPARE(status(), QString("Ready"));
        QVERIFY2(backend.error().isEmpty(),qPrintable(backend.error()));
        QTest::qWait(300);
        backend.dismiss();
        QTest::qWait(100);
        QTRY_VERIFY(find("review")->isEnabled());
        click("review");
        QTRY_VERIFY(find("verified") && find("verified")->isVisible());
        QVERIFY(!find("install")->isEnabled());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!find("verified") || !find("verified")->isVisible());
        QVERIFY(backend.records().isEmpty());
        click("review");
        QTRY_VERIFY(find("verified") && find("verified")->isVisible());
        QTest::qWait(250);
        click("verified");
        click("install");
        QTRY_VERIFY(backend.operation().isEmpty());
        QVERIFY2(backend.error().isEmpty(),qPrintable(backend.error()));
        QCOMPARE(backend.records().size(), 1);
        QTest::qWait(250);
        click("tab1");
        QTRY_VERIFY(backend.operation().isEmpty());
        QTest::qWait(150);
        snapshot("records");
        backend.clear();
        click("details0");
        QTest::qWait(150);
        click("downloadSaved0");
        QTRY_VERIFY(find("format-der") && find("format-der")->isVisible());
        QTest::qWait(250);
        click("format-der");
        QTRY_COMPARE(downloaded.size(), 1);
        QFile saved(downloaded.takeFirst()[0].toString());
        QVERIFY(saved.open(QIODevice::ReadOnly));
        QCOMPARE(saved.readAll(), device.certificate.toDer());
        QCOMPARE(device.connections, fetchCount);
        click("closeDownloads");
        QTRY_VERIFY(!find("format-der") || !find("format-der")->isVisible());
        backend.fetch(url);
        QTRY_VERIFY(backend.operation().isEmpty());
        const auto connections = device.connections;
        click("checkAll");
        QTRY_VERIFY(backend.operation().isEmpty());
        QCOMPARE(device.connections, connections + 1);
        QCOMPARE(backend.records().first().toMap()["store"].toString(), "present");
        QCOMPARE(backend.records().first().toMap()["server"].toString(), "match");
        click("metric3");
        QTRY_VERIFY(!find("remove0"));
        click("metric0");
        QTRY_VERIFY(find("remove0"));
        click("alertsButton");
        QTest::qWait(250);
        snapshot("alerts");
        click("option2");
        QTest::keyClick(window, Qt::Key_Escape);
        QTest::qWait(250);
        QVERIFY(!QFile::exists(temp.filePath("calls")));
        click("alertsButton");
        QTest::qWait(250);
        click("option1");
        click("saveAlerts");
        QTRY_COMPARE(backend.alertMode(), 1);
        QTest::qWait(250);
        // A five-day certificate triggers the seven-day reminder once.
        QCOMPARE(alerts.run(stores)["sent"].toBool(), true);
        QCOMPARE(alerts.run(stores)["sent"].toBool(), false);
        QCOMPARE(device.connections, connections + 1);
        click("alertsButton");
        QTest::qWait(250);
        click("testAlert");
        QTRY_VERIFY(backend.operation().isEmpty());
        QFile sent(temp.filePath("sent"));
        QVERIFY(sent.open(QIODevice::ReadOnly));
        const auto command = sent.readAll();
        QVERIFY(command.startsWith("notification send --app-name OmaCertInstall"));
        QVERIFY(command.endsWith(" open --dashboard\n"));
        QVERIFY(!command.contains("127.0.0.1"));
        device.close();
        alerts.configure(stores, 2);
        QCOMPARE(alerts.run(stores)["sent"].toBool(), false);
        QCOMPARE(alerts.run(stores)["sent"].toBool(), true);
        QCOMPARE(alerts.run(stores)["sent"].toBool(), false);
        backend.audit();
        QTRY_VERIFY(backend.operation().isEmpty());
        QCOMPARE(backend.records().first().toMap()["server"].toString(), "unreachable");
        alerts.configure(stores, 0);
        QFile calls(temp.filePath("calls"));
        QVERIFY(calls.open(QIODevice::ReadOnly));
        const auto scheduled = calls.readAll();
        QVERIFY(scheduled.contains("--user enable --now omacertinstall-notify.timer"));
        QVERIFY(scheduled.contains("--user disable --now omacertinstall-notify.timer"));
        QCOMPARE(alerts.run(stores)["enabled"].toBool(), false);
        QTest::qWait(280);
        backend.dismiss();
        QTest::qWait(100);

        // A damaged record is named under Managed until it is dealt with. It
        // hides neither the others nor what an action reports.
        const QString damaged = config + "/records/chromium_" + QString(64, '1') + ".json";
        put(damaged, "not JSON");
        QVERIFY(!find("damaged0"));
        backend.refresh();
        QTRY_VERIFY(find("damaged0") && find("damaged0")->isVisible());
        QCOMPARE(backend.damaged().first().toMap()["file"].toString(), damaged);
        QCOMPARE(backend.records().size(), 1);
        QVERIFY2(backend.error().isEmpty(),qPrintable(backend.error()));
        QTest::qWait(150);
        snapshot("damaged");
        click("remove0");
        QTRY_VERIFY(find("confirmRemove") && find("confirmRemove")->isVisible());
        QTest::qWait(250);
        snapshot("remove");
        click("confirmRemove");
        QTRY_VERIFY(backend.operation().isEmpty());
        QVERIFY2(backend.error().isEmpty(),qPrintable(backend.error()));
        QVERIFY(backend.records().isEmpty());
        QVERIFY(!backend.notice().isEmpty());
        QVERIFY(find("damaged0") && find("damaged0")->isVisible());
        QVERIFY(QFile::remove(damaged));
        backend.refresh();
        QTRY_VERIFY(!find("damaged0"));
        QTRY_VERIFY(!find("confirmRemove") || !find("confirmRemove")->isVisible());
        backend.dismiss();
        QTest::qWait(150);

        // A disposable process with the browser's executable name, singleton
        // and real POSIX lock. Only the temporary launcher may be invoked.
        QVERIFY(QFile::remove(temp.filePath("chromium")));
        put(temp.filePath("chromium"), "#!/bin/sh\necho \"$*\" >> \"" + temp.filePath("launched").toUtf8() + "\"\n");
        QVERIFY(QDir().mkpath(temp.filePath("bin")));
        auto mock = temp.filePath("bin/chromium");
        QVERIFY(QFile::copy(QStandardPaths::findExecutable("python3"), mock));
        acquire(mock);
        QVERIFY(QFile::link(temp.filePath("testhost-" + QString::number(holder.processId())), config + "/chromium/SingletonLock"));
        QVERIFY_THROWS_EXCEPTION(Problem, Restart::stop(stores, fake, target));
        QVERIFY(holder.state() == QProcess::Running);
        click("tab0");
        QTRY_VERIFY(backend.operation().isEmpty());
        QTRY_COMPARE(status(), QString("In use · PID %1").arg(holder.processId()));
        click("target-chromium");
        click("restartBrowsers");
        QVERIFY(window->property("restartBrowsers").toBool());
        QTest::qWait(180);
        snapshot("restart");
        click("review");
        QTRY_VERIFY(find("verified") && find("verified")->isVisible());
        QTest::qWait(250);
        snapshot("restart-dialog");
        QCOMPARE(find("install")->property("text").toString(), "Install & restart");
        QVERIFY(!find("install")->isEnabled());
        QVERIFY(holder.state() == QProcess::Running);
        click("verified");
        click("install");
        QTRY_VERIFY(backend.operation().isEmpty());
        QVERIFY2(backend.error().isEmpty(), qPrintable(backend.error()));
        QTRY_VERIFY(holder.state() == QProcess::NotRunning);
        QTRY_VERIFY(QFile::exists(temp.filePath("launched")));
        QFile launches(temp.filePath("launched"));
        QVERIFY(launches.open(QIODevice::ReadOnly));
        QCOMPARE(launches.readAll(), QByteArray("--profile-directory=Default\n"));
        QCOMPARE(backend.records().size(), 1);
        QVERIFY(!window->property("restartBrowsers").toBool());
        QVERIFY(!find("review")->property("glow").toBool());
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
    }
};

QTEST_MAIN(Workflow)
#include "workflow.moc"
