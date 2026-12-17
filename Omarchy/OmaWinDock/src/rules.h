#pragma once

#include <QJSEngine>
#include <QVariantMap>

// OmaWinDock's settings rules: defaults, limits and how a value is cleaned
// up. They are the dock plugin's own WinDockModel.js, compiled into the app
// from plugin/ and run here, so the app and the dock can never disagree on
// what a setting means.
class Rules {
public:
    Rules();

    bool valid() const { return m_valid; }
    QVariantMap defaults() const;
    QVariantMap normalize(const QVariantMap &raw) const;
    // The settings file's text, read as leniently as the dock reads it.
    QVariantMap parse(const QByteArray &text) const;
    QString release() const;
    int iconSizePreset(const QString &name) const;
    int iconSizeMin() const;
    int iconSizeMax() const;

private:
    QJSValue global(const QString &name) const;

    mutable QJSEngine m_engine;
    bool m_valid = false;
};
