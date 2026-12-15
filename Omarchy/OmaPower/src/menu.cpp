#include "applier.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

namespace {

// Match MenuModel.js: whole-line comments and a trailing comma are valid.
// Parse a copy and edit the original in place so user comments survive.
QJsonObject parse(QString text) {
    text.remove(QRegularExpression(R"(^[ \t]*//[^\n]*)", QRegularExpression::MultilineOption));
    text.replace(QRegularExpression(R"(,(\s*[}\]]))"), "\\1");
    return QJsonDocument::fromJson(text.toUtf8()).object();
}

}  // namespace

QString Applier::menuEntry(bool install) {
    const QString path = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                         + "/omarchy/extensions/omarchy-menu.jsonc";
    const QString key = "setup.omapower";
    const QString entry = QStringLiteral(
        "\n  \"setup.omapower\": {\"icon\":\"󱐋\",\"label\":\"OmaPower\","
        "\"description\":\"Power plans, idle timers and battery settings\","
        "\"action\":\"omarchy-launch-or-focus omapower\",\"when\":\"command -v omapower\"},\n");
    QFile file(path);
    QString text = "{\n}\n";
    if (file.exists()) {
        if (!file.open(QIODevice::ReadOnly)) return path + ": " + file.errorString();
        const QByteArray bytes = file.readAll();
        if (file.error() != QFile::NoError || !bytes.isValidUtf8()) return "Cannot read " + path;
        text = QString::fromUtf8(bytes);
    } else if (!install) {
        return {};
    }
    if (install) {
        // Find the opening brace outside comments. For the optional items
        // wrapper the postcondition below guards against ambiguous input.
        QString code = text;
        const QRegularExpression comments(R"(^[ \t]*//[^\n]*)", QRegularExpression::MultilineOption);
        auto matches = comments.globalMatch(text);
        while (matches.hasNext()) {
            const auto match = matches.next();
            code.replace(match.capturedStart(), match.capturedLength(), QString(match.capturedLength(), ' '));
        }
        if (code.trimmed().isEmpty()) {
            text.prepend("{}\n");
            code.prepend("{}\n");
        }
        const auto original = parse(text);
        const bool wrapped = original.value("items").isObject();
        const auto rows = wrapped ? original.value("items").toObject() : original;
        if (rows.contains(key)) return {};
        const auto open = wrapped ? QRegularExpression(R"("items"\s*:\s*\{)").match(code).capturedEnd()
                                  : code.indexOf('{') + 1;
        if (open <= 0) return "Cannot locate the menu in " + path;
        text.insert(open, entry);
        const auto updated = parse(text);
        auto after = wrapped ? updated.value("items").toObject() : updated;
        if (after.take(key).toObject().value("label") != "OmaPower" || after != rows)
            return "Cannot safely extend " + path;
    } else {
        const auto position = text.indexOf(entry);
        if (position < 0) return {}; // A user-supplied or edited entry belongs to them.
        text.remove(position, entry.size());
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile out(path);
    out.setDirectWriteFallback(false);
    const QByteArray bytes = text.toUtf8();
    if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size() || !out.commit())
        return path + ": " + out.errorString();
    return {};
}
