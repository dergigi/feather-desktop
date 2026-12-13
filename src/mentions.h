#pragma once
#include <QColor>
#include <QQuickTextDocument>
#include <QVariantMap>

class Mentions final : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    Q_INVOKABLE QVariantMap snapshot(QQuickTextDocument *field) const;
    Q_INVOKABLE void restore(QQuickTextDocument *field, QVariantMap draft, QColor color) const;
    Q_INVOKABLE int insert(QQuickTextDocument *field, int start, int end, QVariantMap person, QColor color) const;
};
