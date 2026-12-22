#include "demo.h"

#include <cmath>
#include <vector>

Demo::Demo(QObject *parent) : QObject(parent) {
    m_timer.setInterval(20);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, [this] { write(m_clock.elapsed() * 48 + 4096 - m_frame); });
}

void Demo::start() {
    write(4096);
    m_clock.start();
    m_timer.start();
}

void Demo::write(int64_t frames) {
    constexpr double Tau = 6.283185307179586;
    static const double chords[4][4] = {
        {110.00, 220.00, 261.63, 329.63}, {87.31, 174.61, 220.00, 261.63},
        {130.81, 196.00, 261.63, 329.63}, {98.00, 196.00, 246.94, 293.66}};
    static const int melody[16] = {0, 7, 12, 7, 3, 10, 15, 10, 5, 12, 17, 12, 7, 14, 19, 14};
    if (frames <= 0)
        return;
    std::vector<float> samples(frames * 2);
    for (int64_t i = 0; i < frames; ++i, ++m_frame) {
        const double t = m_frame / 48000.;
        const double beat = std::fmod(t, .6), bar = std::fmod(t, 2.4);
        const double *chord = chords[int(t / 2.4) % 4];
        double left = 0, right = 0;
        // A pad, swelling with each bar, a little wider than the speakers.
        for (int n = 0; n < 4; ++n) {
            for (int h = 1; h <= 7; ++h) {
                const double loud = .055 / std::pow(h, 1.05) * (.55 + .45 * std::sin(Tau * bar / 4.8));
                left += loud * std::sin(Tau * chord[n] * h * 1.0013 * t + n + h);
                right += loud * std::sin(Tau * chord[n] * h * .9987 * t + n * 2 + h);
            }
        }
        // A kick on every beat.
        const double kick = std::sin(Tau * (48 * beat + 9 * (1 - std::exp(-beat * 28)))) * std::exp(-beat * 9) * .55;
        // A plucked melody wandering between the channels.
        const int note = int(t / .3);
        const double since = std::fmod(t, .3);
        const double pitch = 440 * std::pow(2., melody[note % 16] / 12.);
        double pluck = 0;
        for (int h = 1; h <= 6; ++h)
            pluck += std::sin(Tau * pitch * h * since) * std::exp(-since * (7 + 3 * h)) / h * .16;
        const double side = .5 + .4 * std::sin(note * 1.3);
        // Hats between the beats.
        m_random = m_random * 1664525 + 1013904223;
        const double hiss = (m_random / 2147483648. - 1) * std::exp(-std::fmod(t + .3, .6) * 26) * .10;
        samples[i * 2] = float((left + kick + pluck * side + hiss) * .5);
        samples[i * 2 + 1] = float((right + kick + pluck * (1 - side) - hiss * .7) * .5);
    }
    m_ring.write(samples.data(), frames);
}
