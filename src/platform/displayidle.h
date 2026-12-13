#pragma once

#include <QObject>
#include <memory>

class QWindow;

// Owned by the application, with one short-lived request per playback interval.
class DisplayIdle final : public QObject {
    Q_OBJECT
public:
    DisplayIdle();
    ~DisplayIdle() override;
    Q_INVOKABLE void setPlaying(QWindow *window, bool playing);

private:
    struct State;
    std::unique_ptr<State> state;
};
