// Adapted from Omacut (MIT, copyright David Heinemeier Hansson).
#pragma once
#include <QObject>
#include <QVariantList>

class FilePicker : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    virtual void open(bool imagesOnly) = 0;
    virtual void cancel() = 0;
signals:
    void selected(const QVariantList &files);
    void failed(const QString &message);
};
