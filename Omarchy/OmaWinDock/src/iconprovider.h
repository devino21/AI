#pragma once

#include <QQuickImageProvider>

// image://appicon/<name>: an app's icon by the name its desktop entry gives,
// from the icon theme, the hicolor fallback theme, or pixmaps, for the sample
// dock in the settings window. Nothing found gives a null image, and the
// window draws the app's initial instead.
class IconProvider : public QQuickImageProvider {
public:
    IconProvider();
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

    // The file an icon name resolves to outside the icon theme, or empty.
    static QString findIconFile(const QString &name);
};
