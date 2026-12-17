#include "iconprovider.h"

#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QStandardPaths>

IconProvider::IconProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}

QString IconProvider::findIconFile(const QString &name) {
    if (name.isEmpty() || name.contains("..")) return {};
    if (QDir::isAbsolutePath(name)) return QFileInfo::exists(name) ? name : QString();

    // User icons first, as Omarchy's own icon index prefers them, then the
    // system's; the largest bitmap after a scalable one.
    QStringList roots = QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, "icons", QStandardPaths::LocateDirectory);
    const QStringList themes = {"hicolor", "Adwaita", "AdwaitaLegacy"};
    const QStringList sizes = {"scalable", "512x512", "256x256", "128x128", "96x96", "64x64", "48x48"};
    for (const QString &root : roots) {
        for (const QString &theme : themes) {
            for (const QString &size : sizes) {
                for (const QString &ext : {QStringLiteral(".svg"), QStringLiteral(".png")}) {
                    const QString path = root + "/" + theme + "/" + size + "/apps/" + name + ext;
                    if (QFileInfo::exists(path)) return path;
                }
            }
        }
        for (const QString &ext : {QStringLiteral(".svg"), QStringLiteral(".png")}) {
            const QString path = root + "/" + name + ext;
            if (QFileInfo::exists(path)) return path;
        }
    }
    for (const QString &pixmaps : QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, "pixmaps", QStandardPaths::LocateDirectory)) {
        for (const QString &ext : {QStringLiteral(".svg"), QStringLiteral(".png")}) {
            const QString path = pixmaps + "/" + name + ext;
            if (QFileInfo::exists(path)) return path;
        }
    }
    return {};
}

QImage IconProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize) {
    const QSize wanted = requestedSize.isValid() && !requestedSize.isEmpty() ? requestedSize : QSize(96, 96);
    QIcon icon = QIcon::fromTheme(id);
    if (icon.isNull()) {
        const QString file = findIconFile(id);
        if (!file.isEmpty()) icon = QIcon(file);
    }
    const QImage image = icon.isNull() ? QImage() : icon.pixmap(wanted).toImage();
    if (size) *size = image.size();
    return image;
}
