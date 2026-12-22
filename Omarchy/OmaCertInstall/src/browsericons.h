#pragma once

#include <QIcon>
#include <QQuickImageProvider>

class BrowserIcons : public QQuickImageProvider {
public:
    BrowserIcons() : QQuickImageProvider(QQuickImageProvider::Pixmap) {}
    QPixmap requestPixmap(const QString &id, QSize *size, const QSize &requested) override {
        const int pixels = qBound(32, requested.width(), 256);
        const QString fallback = "/usr/share/icons/hicolor/128x128/apps/" + id + ".png";
        auto icon = QIcon::fromTheme(id, QIcon(fallback));
        if (icon.isNull())
            icon = QIcon("/usr/share/icons/hicolor/scalable/apps/" + id + ".svg");
        auto img = icon.pixmap(pixels, pixels);
        if (img.isNull())
            img = QIcon(":/omacertinstall.svg").pixmap(pixels, pixels);
        *size = img.size();
        return img;
    }
};
