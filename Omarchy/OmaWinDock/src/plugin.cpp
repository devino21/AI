#include "plugin.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>

namespace Paths {

QString configHome() {
    const QString xdg = qEnvironmentVariable("XDG_CONFIG_HOME");
    return !xdg.isEmpty() ? xdg : QDir::homePath() + "/.config";
}

QString settingsFile() { return configHome() + "/omawindock/settings.json"; }
QString shellConfig() { return configHome() + "/omarchy/shell.json"; }
QString pluginsDir() { return configHome() + "/omarchy/plugins"; }
QString pluginDir() { return pluginsDir() + "/" + Plugin::id; }
QString menuFile() { return configHome() + "/omarchy/extensions/omarchy-menu.jsonc"; }

}  // namespace Paths

namespace {

QByteArray readAll(const QString &path, bool *ok = nullptr) {
    QFile file(path);
    const bool opened = file.open(QIODevice::ReadOnly);
    if (ok) *ok = opened;
    return opened ? file.readAll() : QByteArray();
}

QString writeAtomically(const QString &path, const QByteArray &bytes) {
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) return "Cannot create " + QFileInfo(path).absolutePath();
    QSaveFile out(path);
    out.setDirectWriteFallback(false);
    if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size() || !out.commit())
        return path + ": " + out.errorString();
    return {};
}

// The files under a folder, relative to it, in a stable order.
QStringList filesUnder(const QString &root) {
    QStringList files;
    QDirIterator it(root, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) files << QDir(root).relativeFilePath(it.next());
    files.sort();
    return files;
}

// Matches the shell's MenuModel.js: whole-line comments and trailing commas
// are allowed. A copy is parsed and the original edited in place, so the
// user's comments survive.
QJsonObject parseJsonc(QString text) {
    text.remove(QRegularExpression(R"(^[ \t]*//[^\n]*)", QRegularExpression::MultilineOption));
    text.replace(QRegularExpression(R"(,(\s*[}\]]))"), "\\1");
    return QJsonDocument::fromJson(text.toUtf8()).object();
}

const QString kMenuKey = QStringLiteral("setup.omawindock");

// The Nerd Font dock glyph (md-dock-bottom), as the menu's other rows use.
QString menuEntryText() {
    return QStringLiteral("\n  \"setup.omawindock\": {\"icon\":\"") + QString::fromUcs4(U"\U000F10A9", 1)
           + QStringLiteral("\",\"label\":\"OmaWinDock\","
                            "\"description\":\"Windows 11 style dock: open-app lines, window previews and taskbar settings\","
                            "\"action\":\"omarchy-launch-or-focus omawindock\",\"when\":\"command -v omawindock\"},\n");
}

}  // namespace

namespace SettingsFile {

QByteArray read() {
    return readAll(Paths::settingsFile());
}

QString write(const QVariantMap &settings) {
    return writeAtomically(Paths::settingsFile(), QJsonDocument(QJsonObject::fromVariantMap(settings)).toJson(QJsonDocument::Indented));
}

}  // namespace SettingsFile

namespace Plugin {

QStringList bundledFiles() {
    return filesUnder(":/plugin");
}

QString bundledVersion() {
    return QJsonDocument::fromJson(readAll(":/plugin/manifest.json")).object().value("version").toString();
}

bool installed() {
    return QFileInfo::exists(Paths::pluginDir() + "/manifest.json");
}

bool current() {
    if (!installed()) return false;
    const QStringList bundled = bundledFiles();
    if (filesUnder(Paths::pluginDir()) != bundled) return false;
    for (const QString &name : bundled) {
        if (readAll(":/plugin/" + name) != readAll(Paths::pluginDir() + "/" + name)) return false;
    }
    return true;
}

QString install(bool *changed) {
    if (changed) *changed = false;
    const QString root = Paths::pluginDir();
    const QStringList bundled = bundledFiles();
    if (bundled.isEmpty()) return "This build of OmaWinDock carries no dock plugin";
    for (const QString &name : bundled) {
        const QByteArray bytes = readAll(":/plugin/" + name);
        bool exists = false;
        if (readAll(root + "/" + name, &exists) == bytes && exists) continue;
        if (const QString error = writeAtomically(root + "/" + name, bytes); !error.isEmpty()) return error;
        if (changed) *changed = true;
    }
    // A file an older release shipped and this one doesn't would still be
    // loaded by the shell, so it goes.
    for (const QString &name : filesUnder(root)) {
        if (bundled.contains(name)) continue;
        if (!QFile::remove(root + "/" + name)) return "Cannot remove " + root + "/" + name;
        if (changed) *changed = true;
    }
    return {};
}

QString remove() {
    QDir dir(Paths::pluginDir());
    if (!dir.exists()) return {};
    return dir.removeRecursively() ? QString() : "Cannot remove " + dir.path();
}

QJsonObject readShellConfig() {
    return QJsonDocument::fromJson(readAll(Paths::shellConfig())).object();
}

bool enabled(const QJsonObject &shellConfig) {
    for (const QJsonValue &value : shellConfig.value("disabledPlugins").toArray()) {
        if (value.toString() == id) return false;
    }
    for (const QJsonValue &value : shellConfig.value("plugins").toArray()) {
        const QJsonObject entry = value.toObject();
        if (value.toString() == id || entry.value("id").toString() == id)
            return !entry.contains("enabled") || entry.value("enabled").toBool();
    }
    return false;
}

bool menuEntryInstalled() {
    const QJsonObject menu = parseJsonc(QString::fromUtf8(readAll(Paths::menuFile())));
    const QJsonObject rows = menu.value("items").isObject() ? menu.value("items").toObject() : menu;
    return rows.contains(kMenuKey);
}

QString menuEntry(bool add) {
    const QString path = Paths::menuFile();
    const QString entry = menuEntryText();
    QString text = "{\n}\n";
    if (QFileInfo::exists(path)) {
        bool ok = false;
        const QByteArray bytes = readAll(path, &ok);
        if (!ok || !bytes.isValidUtf8()) return "Cannot read " + path;
        text = QString::fromUtf8(bytes);
    } else if (!add) {
        return {};
    }

    if (add) {
        // The opening brace outside comments: blank the comments out of a
        // copy, so a brace in one can't be mistaken for it.
        QString code = text;
        auto comments = QRegularExpression(R"(^[ \t]*//[^\n]*)", QRegularExpression::MultilineOption).globalMatch(text);
        while (comments.hasNext()) {
            const auto match = comments.next();
            code.replace(match.capturedStart(), match.capturedLength(), QString(match.capturedLength(), ' '));
        }
        if (code.trimmed().isEmpty()) {
            text.prepend("{}\n");
            code.prepend("{}\n");
        }
        const QJsonObject original = parseJsonc(text);
        const bool wrapped = original.value("items").isObject();
        const QJsonObject rows = wrapped ? original.value("items").toObject() : original;
        if (rows.contains(kMenuKey)) return {};
        const qsizetype open = wrapped ? QRegularExpression(R"("items"\s*:\s*\{)").match(code).capturedEnd()
                                       : code.indexOf('{') + 1;
        if (open <= 0) return "Cannot find the menu in " + path;
        text.insert(open, entry);
        // Only a change that adds exactly this row and keeps every other is
        // written; anything less certain leaves the user's file alone.
        const QJsonObject updated = parseJsonc(text);
        QJsonObject after = wrapped ? updated.value("items").toObject() : updated;
        if (after.take(kMenuKey).toObject().value("label") != QStringLiteral("OmaWinDock") || after != rows)
            return "Cannot safely add OmaWinDock to " + path;
    } else {
        const qsizetype position = text.indexOf(entry);
        if (position < 0) return {};  // An edited entry belongs to the user.
        text.remove(position, entry.size());
    }
    return writeAtomically(path, text.toUtf8());
}

}  // namespace Plugin
