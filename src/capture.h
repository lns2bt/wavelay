#pragma once

#include <QObject>
#include <QTimer>
#include <atomic>

#include "ring.h"

struct pw_thread_loop;
struct pw_stream;

// Listens to whatever the default output is playing, through PipeWire, and
// follows when the user switches to another output. It never touches the
// microphone, and lets the output go to sleep when nothing plays.
class Capture : public QObject {
    Q_OBJECT

public:
    explicit Capture(QObject *parent = nullptr);
    ~Capture() override;

    void start();
    const Ring &ring() const { return m_ring; }

    // Called by PipeWire, on its own thread.
    void process();
    void stateChanged(int state, const char *error);

signals:
    void failed(const QString &reason);
    void running();
    void soundStarted(); // The first sound after listenForSound().

public slots:
    // Asks for one soundStarted(), so nothing has to poll through a silence.
    void listenForSound() { m_waiting = true; }

private:
    void stop();

    Ring m_ring;
    pw_thread_loop *m_loop = nullptr;
    pw_stream *m_stream = nullptr;
    std::atomic<bool> m_waiting{false};
    QTimer m_retry;
};
