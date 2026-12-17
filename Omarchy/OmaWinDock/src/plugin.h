#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>

// Where OmaWinDock keeps things, all under the user's config, so the tests
// can point XDG_CONFIG_HOME at a temp directory.
namespace Paths {
QString configHome();
QString settingsFile();   // OmaWinDock's own settings, which the dock follows
QString shellConfig();    // Omarchy's shell.json: the dock's shared settings
QString pluginsDir();
QString pluginDir();      // the installed dock plugin
QString menuFile();       // Omarchy menu extensions, for Setup > OmaWinDock
}

// OmaWinDock's own settings file, which the dock watches.
namespace SettingsFile {
QByteArray read();
// Saved atomically, so the dock never reads half a file. Returns an error
// message, or an empty string.
QString write(const QVariantMap &settings);
}

// The dock itself is a plugin of the Omarchy shell, compiled into the app
// under :/plugin and written out to the user's plugins folder.
namespace Plugin {
inline const QString id = QStringLiteral("omawindock.dock");
inline const QString sourceId = QStringLiteral("omarchy.dock");

// The plugin's files, relative to its folder, and the release they are.
QStringList bundledFiles();
QString bundledVersion();
// Whether the installed folder holds exactly the bundled files.
bool installed();
bool current();
// Writes the bundled files, replacing what differs and removing what the
// bundle no longer has. changed says whether anything was written. Returns
// an error message, or an empty string.
QString install(bool *changed = nullptr);
QString remove();

QJsonObject readShellConfig();
// Whether shell.json turns the plugin on: listed among the plugins and not
// switched off.
bool enabled(const QJsonObject &shellConfig);

// Adds or removes Setup > OmaWinDock in the Omarchy menu, keeping whatever
// else the user's menu file holds. An entry the user has edited is theirs and
// is left in place. Returns an error message, or an empty string.
QString menuEntry(bool install);
bool menuEntryInstalled();
}
