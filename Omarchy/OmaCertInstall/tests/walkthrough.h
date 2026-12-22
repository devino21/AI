#pragma once

#include <QPainter>
#include <QPainterPath>
#include <QQuickItem>
#include <QQuickWindow>

// Only used by bin/walkthrough. Keep the real window at native scale and
// draw the tutorial captions and pointer outside the application's QML.
class Walkthrough {
    QQuickWindow *window;
    QString dir;
    const int steps;
    int frame = 0;
    QPointF cursor{382, 250};
    QImage screen;

    void paint(int count, qreal pulse = 0) {
        constexpr int inset = 16, top = 82;
        QImage image(screen.width() + inset * 2, screen.height() + top + inset, QImage::Format_RGB32);
        image.fill(QColor("#13121f"));
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        QFont type("Adwaita Sans");
        type.setWeight(QFont::Bold);
        type.setPixelSize(26);
        p.setFont(type);
        p.setPen(QColor("#faf6ff"));
        const int progress = image.width() - 22 - steps * 28;
        const QRect caption(102, 0, progress - 120, top);
        QVERIFY2(p.fontMetrics().horizontalAdvance(title) <= caption.width(), qPrintable(title));
        p.drawText(caption, Qt::AlignVCenter, title);
        const QColor mint("#70f5cc"), pink("#ff83d9");
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#38233e"));
        p.drawRoundedRect(29, 20, 55, 42, 13, 13);
        p.setPen(pink);
        p.drawText(QRect(29, 19, 55, 42), Qt::AlignCenter, QString("0%1").arg(step));
        p.setPen(Qt::NoPen);
        for (int i = 1; i <= steps; ++i) {
            p.setBrush(i < step ? mint : i == step ? pink : QColor("#454157"));
            p.drawRoundedRect(progress + (i-1)*28, 38, 21, 6, 3, 3);
        }
        p.translate(inset, top);
        QPainterPath clip;
        clip.addRoundedRect(QRectF(screen.rect()), 16, 16);
        p.setClipPath(clip);
        p.drawImage(0, 0, screen);
        p.setClipping(false);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor("#524969"), 1));
        p.drawPath(clip);

        if (!deviceHash.isEmpty()) {
            // Read directly from the disposable server fixture. Show both
            // copies together while the review dialog is still on screen.
            const QRect box((screen.width()-540)/2, 18, 540, 101);
            p.setPen(QPen(mint, 1));
            p.setBrush(QColor("#15282d"));
            p.drawRoundedRect(box, 13, 13);
            type.setPixelSize(17);
            p.setFont(type);
            p.setPen(mint);
            p.drawText(box.adjusted(22, 10, -5, -60), Qt::AlignVCenter, "Device console    /    SHA-256");
            QFont mono("monospace");
            mono.setPixelSize(17);
            p.setFont(mono);
            p.setPen(QColor("#f2fffc"));
            QString text;
            for (int i = 0; i < 64; i += 4) {
                if (i) text += i == 32 ? "\n" : " ";
                text += deviceHash.mid(i, 4).toUpper();
            }
            p.drawText(box.adjusted(22, 37, -5, -10), Qt::AlignVCenter, text);
        }
        if (showPointer) {
            p.translate(cursor);
            if (pulse) {
                QColor ring = mint;
                ring.setAlphaF(1 - pulse * .7);
                p.setPen(QPen(ring, 4));
                p.setBrush(Qt::NoBrush);
                const qreal r = 10 + 25 * pulse;
                p.drawEllipse(QPointF(), r, r);
            }
            p.setBrush(QColor("#fcfbff"));
            p.setPen(QPen(QColor("#130e20"), 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPolygon(QPolygonF{{0,0},{3,27},{10,20},{16,32},{22,29},{16,17},{26,16}});
        }
        p.end();
        const QString path = dir + QString("/%1.png").arg(frame++, 4, 10, QChar('0'));
        QVERIFY(image.save(path, "PNG", 82));
        for (int i = 1; i < count; ++i)
            QVERIFY(QFile::link(path, dir + QString("/%1.png").arg(frame++, 4, 10, QChar('0'))));
    }

    int step = 1;
    QString title;

public:
    QString deviceHash;
    bool showPointer = true;

    Walkthrough(QQuickWindow *window, const QString &dir, int steps = 6)
        : window(window), dir(dir), steps(steps) {}

    void chapter(int number, const QString &caption) {
        step = number;
        title = caption;
    }

    void hold(int count, int settle = 200) {
        QTest::qWait(settle);
        screen = window->grabWindow();
        QVERIFY(!screen.isNull());
        paint(count);
    }

    void preview() { QVERIFY(screen.save(dir + "/preview.png")); }

    void dashboard() { QVERIFY(screen.save(dir + "/dashboard.png")); }

    void point(QQuickItem *item, qreal fraction = .5) {
        QVERIFY(item && item->isVisible() && item->isEnabled());
        const QPointF from = cursor;
        const QPointF to = item->mapToScene({item->width() * fraction, item->height() * .5});
        QVERIFY(screen.rect().contains(to.toPoint()));
        for (int i = 1; i <= 10; ++i) {
            const qreal t = i / 10.;
            cursor = from + (to - from) * t*t*(3 - 2*t);
            paint(1);
        }
        for (int i = 1; i <= 5; ++i)
            paint(1, i / 5.);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, to.toPoint());
    }
};
