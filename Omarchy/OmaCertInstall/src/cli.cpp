#include "cli.h"
#include "health.h"
#include "translator.h"

#include <QDir>
#include <QCoreApplication>
#include <QJsonDocument>
#include <QSaveFile>
#include <QTextStream>

namespace {
const char usage[] =
    "OmaCertInstall 1.3.0\n"
    "  omacertinstall [open [URL | --dashboard]]\n"
    "  omacertinstall targets | list | inspect URL | audit [--local] | notify\n"
    "  omacertinstall install URL --target ID --sha256 HEX\n"
    "  omacertinstall remove --target ID --sha256 HEX\n"
    "  omacertinstall skill install\n"
    "Commands accept --json. Verify the fingerprint on the device first.\n"
    "shared-nss applies peer trust to all apps using the same database.\n";

QString installSkill() {
    const QString dir = QDir::homePath() + "/.agents/skills/omacertinstall";
    const QString path = dir + "/SKILL.md";
    QFile resource(":/SKILL.md");
    QSaveFile skill(path);
    skill.setDirectWriteFallback(false);
    if (!resource.open(QIODevice::ReadOnly) || QFileInfo::exists(path) || !QDir().mkpath(dir)
        || !skill.open(QIODevice::WriteOnly) || skill.write(resource.readAll()) != resource.size() || !skill.commit())
        throw Problem{"Could not install skill. Check permissions and whether the skill already exists."};
    return path;
}
}

int commandLine(QStringList args) {
    const bool json = args.removeAll("--json") > 0;
    auto print = [json](const QVariant &value, bool error = false) {
        QTextStream out(error ? stderr : stdout);
        if (!json && value.typeId() == QMetaType::QString)
            out << value.toString() << "\n";
        else
            out << QJsonDocument::fromVariant(value).toJson(json ? QJsonDocument::Compact : QJsonDocument::Indented) << "\n";
        return error ? 1 : 0;
    };
    try {
        const Stores stores;
        const QString cmd = args.isEmpty() ? QString() : args.takeFirst();
        if (cmd == "--help" || cmd == "-h" || cmd == "--version") {
            const QString answer = cmd == "--version" ? "1.3.0" : usage;
            return print(json ? QVariant(QVariantMap{{"text", answer}}) : QVariant(answer));
        }
        if (cmd == "skill" && args == QStringList{"install"})
            return print(QVariantMap{{"installed", installSkill()}});
        if (cmd == "targets" && args.isEmpty()) {
            QVariantList out;
            for (const auto &t : stores.discover())
                out << t.details();
            return print(out);
        }
        if (cmd == "list" && args.isEmpty()) {
            QVariantList out, skipped;
            QStringList lines;
            QList<DamagedRecord> damaged;
            for (const auto &r : stores.receipts(&damaged))
                out << r.details();
            for (const auto &r : damaged) {
                skipped << r.details();
                lines << r.problem << r.file;
            }
            print(out);
            // The list above is still good, so the command succeeds.
            if (!damaged.isEmpty())
                print(json ? QVariant(QVariantMap{{"damaged", skipped}}) : QVariant(lines.join("\n")), true);
            return 0;
        }
        if (cmd == "audit" && (args.isEmpty() || args == QStringList{"--local"})) {
            const auto records = stores.receipts();
            const auto checks = args.isEmpty() ? Health::check(records) : QJsonObject{};
            return print(Health::describe(records, stores.discover(), checks));
        }
        if (cmd == "notify" && args.isEmpty()) {
            Translator translator;
            QCoreApplication::installTranslator(&translator);
            return print(Alerts().run(stores));
        }
        if (cmd == "inspect" && args.size() == 1)
            return print(Certificate::fetch(args.first()).details());
        if (cmd != "install" && cmd != "remove")
            throw Problem{usage};
        const QString url = cmd == "install" && !args.isEmpty() ? args.takeFirst() : QString();
        if (args.size() != 4 || !args.contains("--target") || !args.contains("--sha256"))
            throw Problem{usage};
        const QString id = args.value(args.indexOf("--target") + 1);
        const QString hash = cleanFingerprint(args.value(args.indexOf("--sha256") + 1));
        if (hash.isEmpty() || id.isEmpty())
            throw Problem{usage};
        if (cmd == "install") {
            const auto t = stores.target(id);
            const Certificate cert = Certificate::fetch(url);
            if (cert.fingerprint() != hash)
                throw Problem{"SHA-256 mismatch. Nothing was installed."};
            stores.install(cert, t);
        } else {
            stores.remove(hash, id);
        }
        return print(QVariantMap{{"operation", cmd}, {"target", id}, {"sha256", hash}});
    } catch (const Problem &p) {
        return print(json ? QVariant(QVariantMap{{"error", p.message}}) : QVariant(p.message), true);
    }
}
