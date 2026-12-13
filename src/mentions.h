#pragma once
#include <QColor>
#include <QJsonObject>
#include <QQuickTextDocument>
#include <QVariantMap>

class QTextDocument;

class Mentions final : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    // Share the reader's verified snapshot. Typing never requests profiles.
    void setProfiles(QHash<QString, QJsonObject> data) { profiles = std::move(data); }
    QJsonObject profile(const QString &key) const { return profiles.value(key); }
    Q_INVOKABLE bool atLabel(QQuickTextDocument *field, int position) const;
    Q_INVOKABLE QString selection(QQuickTextDocument *field, int start, int end) const;
    Q_INVOKABLE void compact(QQuickTextDocument *field, QColor color) const;
    Q_INVOKABLE QVariantMap snapshot(QQuickTextDocument *field) const;
    Q_INVOKABLE void restore(QQuickTextDocument *field, QVariantMap draft, QColor color) const;
    Q_INVOKABLE int insert(QQuickTextDocument *field, int start, int end, QVariantMap person, QColor color) const;
private:
    QHash<QString, QJsonObject> profiles;
    void formatPointers(QTextDocument *document, QColor color, const QVariantList &saved, bool restore) const;
};
