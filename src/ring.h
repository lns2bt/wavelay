#pragma once

#include <atomic>
#include <cstdint>
#include <vector>

// The last few seconds of stereo sound, written by the PipeWire thread and
// read by the GUI thread. The reader stays far behind the point where the
// writer would overtake it, so a plain ring with one atomic counter is enough.
class Ring {
public:
    static constexpr int64_t Frames = 1 << 18; // 5.4 s at 48 kHz

    Ring() : m_samples(Frames * 2, 0.f) {}

    void write(const float *interleaved, int64_t frames) {
        const int64_t start = m_written.load(std::memory_order_relaxed);
        for (int64_t i = 0; i < frames; ++i) {
            const int64_t at = ((start + i) & (Frames - 1)) * 2;
            m_samples[at] = interleaved[i * 2];
            m_samples[at + 1] = interleaved[i * 2 + 1];
        }
        m_written.store(start + frames, std::memory_order_release);
    }

    int64_t written() const { return m_written.load(std::memory_order_acquire); }

    // The `frames` frames before `end`. What hasn't been recorded reads as silence.
    void read(int64_t end, int64_t frames, float *left, float *right) const {
        const int64_t last = written();
        for (int64_t i = 0; i < frames; ++i) {
            const int64_t at = end - frames + i;
            const bool known = at >= 0 && at < last && at >= last - Frames;
            left[i] = known ? m_samples[(at & (Frames - 1)) * 2] : 0.f;
            right[i] = known ? m_samples[(at & (Frames - 1)) * 2 + 1] : 0.f;
        }
    }

private:
    std::vector<float> m_samples;
    std::atomic<int64_t> m_written{0};
};

// Sound arrives in chunks of 20 to 40 ms, the screen refreshes every 16. This
// turns the chunks into a position that moves evenly, one frame time at a time.
class Playhead {
public:
    explicit Playhead(double rate = 48000) : m_rate(rate) {}

    int64_t advance(double seconds, int64_t written) {
        if (written != m_written) {
            m_chunk = m_written ? std::min<int64_t>(written - m_written, 4096) : 1024;
            m_written = written;
            m_quiet = 0;
        } else {
            m_quiet += seconds;
        }
        m_position += seconds * m_rate;
        // With nothing arriving (the player paused and the sink went to sleep)
        // it runs on past the last sample, into silence.
        if (m_quiet < .15) {
            const double error = double(written - m_chunk) - m_position;
            m_position += std::abs(error) > 6000 ? error : error * .03;
        }
        return int64_t(m_position);
    }

private:
    double m_rate;
    double m_position = 0;
    double m_quiet = 0;
    int64_t m_written = 0;
    int64_t m_chunk = 1024;
};
