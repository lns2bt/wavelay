#pragma once

#include <QObject>
#include <QTimer>
#include <QElapsedTimer>
#include <cstdint>

#include "ring.h"

// A few bars of made-up music written straight into a ring, without playing
// anything: for screenshots, tests, and trying the pictures in silence.
class Demo : public QObject {
    Q_OBJECT

public:
    explicit Demo(QObject *parent = nullptr);
    void start();
    void write(int64_t frames); // The next frames of the tune, at once.
    const Ring &ring() const { return m_ring; }

private:
    Ring m_ring;
    QTimer m_timer;
    QElapsedTimer m_clock;
    int64_t m_frame = 0;
    uint32_t m_random = 1;
};
