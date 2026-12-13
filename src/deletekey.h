#pragma once
#include <QKeyEvent>
#include <QQuickItem>
#include <QQuickWindow>

// A Shortcut consumes the initial Delete press but cannot observe early release.
class DeleteKey final : public QObject {
    Q_OBJECT
signals:
    void pressed();
    void released(bool coast);

protected:
    bool eventFilter(QObject *object, QEvent *event) override {
        if (held && (event->type() == QEvent::WindowDeactivate || event->type() == QEvent::FocusOut)) {
            held = false;
            emit released(false);
        }
        if (event->type() != QEvent::KeyPress && event->type() != QEvent::KeyRelease) return false;
        const auto key = static_cast<QKeyEvent *>(event);
        if (key->key() != Qt::Key_Delete) return false;
        if (key->isAutoRepeat()) return held;
        if (event->type() == QEvent::KeyRelease) {
            if (!held) return false;
            held = false;
            emit released(true);
            return true;
        }
        if (held) return true;
        auto *window = qobject_cast<QQuickWindow *>(object);
        if (!window || key->modifiers() || !window->property("canHoldDelete").toBool()) return false;
        auto *focus = window->activeFocusItem();
        if (focus && focus->flags().testFlag(QQuickItem::ItemAcceptsInputMethod)
            && !focus->property("readOnly").toBool()) return false;
        held = true;
        emit pressed();
        return true;
    }
private:
    bool held = false;
};
