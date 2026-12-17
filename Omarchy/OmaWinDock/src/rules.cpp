#include "rules.h"

#include <QFile>

Rules::Rules() {
    QFile file(":/plugin/WinDockModel.js");
    if (!file.open(QIODevice::ReadOnly)) return;
    const QJSValue result = m_engine.evaluate(QString::fromUtf8(file.readAll()), "WinDockModel.js");
    m_valid = !result.isError() && global("normalizeSettings").isCallable();
}

QJSValue Rules::global(const QString &name) const {
    return m_engine.globalObject().property(name);
}

QVariantMap Rules::defaults() const {
    return normalize({});
}

QVariantMap Rules::normalize(const QVariantMap &raw) const {
    if (!m_valid) return {};
    const QJSValue result = global("normalizeSettings").call({m_engine.toScriptValue(raw)});
    return result.isError() ? QVariantMap{} : result.toVariant().toMap();
}

QVariantMap Rules::parse(const QByteArray &text) const {
    if (!m_valid) return {};
    const QJSValue result = global("parseSettings").call({QJSValue(QString::fromUtf8(text))});
    return result.isError() ? defaults() : result.toVariant().toMap();
}

QString Rules::release() const {
    return global("RELEASE").toString();
}

int Rules::iconSizePreset(const QString &name) const {
    return global("ICON_SIZE_PRESETS").property(name).toInt();
}

int Rules::iconSizeMin() const {
    return global("ICON_SIZE_MIN").toInt();
}

int Rules::iconSizeMax() const {
    return global("ICON_SIZE_MAX").toInt();
}
