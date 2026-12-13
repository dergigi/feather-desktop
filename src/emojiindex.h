#pragma once

#include <QObject>
#include <QThreadPool>
#include <QTimer>
#include <QVariantList>

class EmojiIndex final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList results READ results NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool failed READ failed NOTIFY changed)
public:
    explicit EmojiIndex(QObject *parent = nullptr);
    ~EmojiIndex() override;
    QVariantList results() const { return rows; }
    bool busy() const { return loading; }
    bool failed() const { return unavailable; }
    Q_INVOKABLE void search(QString query, QVariantList custom, QString category);
    Q_INVOKABLE void clear();
signals:
    void changed();
private:
    QThreadPool worker;
    QTimer debounce;
    QString term, group;
    QVariantList choices, rows;
    quint64 generation = 0;
    bool loading = false;
    bool unavailable = false;
};
