#include "analyzer.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr float Pi = 3.14159265358979f;
constexpr float RangeDb = 44; // From the bottom of the picture to the top.
constexpr float QuietestCeiling = -58; // Below this, quiet stays quiet.

std::vector<float> hann(int size) {
    std::vector<float> window(size);
    for (int i = 0; i < size; ++i)
        window[i] = .5f - .5f * std::cos(2 * Pi * i / (size - 1));
    return window;
}

// How far to move toward a target in this frame, whatever the frame rate.
float step(float seconds, float timeConstant) { return 1 - std::exp(-seconds / timeConstant); }

float smoothstep(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.f, 1.f);
    return t * t * (3 - 2 * t);
}

} // namespace

Fft::Fft(int size) : m_size(size), m_reversed(size), m_twiddles(size / 2) {
    int bits = 0;
    while ((1 << bits) < size)
        ++bits;
    for (int i = 0; i < size; ++i) {
        int reversed = 0;
        for (int b = 0; b < bits; ++b)
            reversed |= ((i >> b) & 1) << (bits - 1 - b);
        m_reversed[i] = reversed;
    }
    for (int i = 0; i < size / 2; ++i)
        m_twiddles[i] = std::polar(1.f, -2 * Pi * i / size);
}

void Fft::run(std::vector<std::complex<float>> &data) const {
    for (int i = 0; i < m_size; ++i)
        if (i < m_reversed[i])
            std::swap(data[i], data[m_reversed[i]]);
    for (int half = 1; half < m_size; half *= 2) {
        const int stride = m_size / (half * 2);
        for (int start = 0; start < m_size; start += half * 2) {
            for (int i = 0; i < half; ++i) {
                // Written out: std::complex's product checks for NaN on every call.
                const auto w = m_twiddles[i * stride];
                const auto b = data[start + i + half];
                const std::complex<float> t(b.real() * w.real() - b.imag() * w.imag(),
                                            b.real() * w.imag() + b.imag() * w.real());
                data[start + i + half] = data[start + i] - t;
                data[start + i] += t;
            }
        }
    }
}

Analyzer::Analyzer(float rate) : m_rate(rate), m_fineWindow(hann(4096)), m_coarseWindow(hann(1024)) {
    const float ratio = std::pow(HighHz / LowHz, .5f / (Bands - 1));
    for (int i = 0; i < Bands; ++i) {
        const float center = bandFrequency(i);
        auto bins = [&](const Fft &fft) {
            const float width = m_rate / fft.size();
            const int count = fft.size() / 2;
            Bins b;
            b.below = std::clamp(int(center / width), 0, count - 2);
            const float t = std::clamp(center / width - b.below, 0.f, 1.f);
            b.between = t * t * (3 - 2 * t);
            b.from = std::min(int(std::ceil(center / ratio / width)), count);
            b.to = std::min(int(std::ceil(center * ratio / width)), count);
            return b;
        };
        // Bass needs the long window to tell notes apart, treble the short one
        // to stay on the beat. Music loses about as much per octave as the tilt
        // gives back; without it, treble never shows.
        m_bands[i] = {bins(m_fineFft), bins(m_coarseFft),
                      smoothstep(std::log2(350.f), std::log2(1400.f), std::log2(center)),
                      3.6f * std::log2(center / 1000.f), center < 160 ? 0 : center < 2500 ? 1 : 2};
    }
}

float Analyzer::bandFrequency(int band) {
    return LowHz * std::pow(HighHz / LowHz, float(band) / (Bands - 1));
}

// One FFT does both channels: left as the real part, right as the imaginary
// one, taken apart again by symmetry.
void Analyzer::magnitudes(const Fft &fft, const std::vector<float> &window, const float *left, const float *right,
                          std::vector<float> &outLeft, std::vector<float> &outRight) {
    const int size = fft.size();
    m_work.resize(size);
    for (int i = 0; i < size; ++i)
        m_work[i] = {left[i] * window[i], right[i] * window[i]};
    fft.run(m_work);
    outLeft.resize(size / 2);
    outRight.resize(size / 2);
    // A full-scale sine comes out as 1: the window halves it, and half of the
    // rest sits in the negative frequencies.
    const float scale = 4.f / size;
    for (int i = 0; i < size / 2; ++i) {
        const auto a = m_work[i], b = std::conj(m_work[(size - i) & (size - 1)]);
        // std::norm rather than std::abs, which guards against overflow at some cost.
        outLeft[i] = std::sqrt(std::norm(a + b)) * .5f * scale;
        outRight[i] = std::sqrt(std::norm(a - b)) * .5f * scale;
    }
}

float Analyzer::bandDecibels(const std::vector<float> &fine, const std::vector<float> &coarse, const Band &band) const {
    auto strongest = [](const std::vector<float> &values, const Bins &bins) {
        float found = values[bins.below] * (1 - bins.between) + values[bins.below + 1] * bins.between;
        for (int i = bins.from; i < bins.to; ++i)
            found = std::max(found, values[i]);
        return found;
    };
    float value = 0;
    if (band.high < 1)
        value += strongest(fine, band.fine) * (1 - band.high);
    if (band.high > 0)
        value += strongest(coarse, band.coarse) * band.high;
    return 20 * std::log10(value + 1e-7f) + band.tilt;
}

void Analyzer::update(const float *left, const float *right, float seconds) {
    seconds = std::clamp(seconds, .001f, .1f);
    magnitudes(m_fineFft, m_fineWindow, left, right, m_fineLeft, m_fineRight);
    const int newest = Window - m_coarseFft.size();
    magnitudes(m_coarseFft, m_coarseWindow, left + newest, right + newest, m_coarseLeft, m_coarseRight);

    Spectrum rawLeft, rawRight;
    float loudest = -140;
    for (int i = 0; i < Bands; ++i) {
        rawLeft[i] = bandDecibels(m_fineLeft, m_coarseLeft, m_bands[i]);
        rawRight[i] = bandDecibels(m_fineRight, m_coarseRight, m_bands[i]);
        loudest = std::max({loudest, rawLeft[i], rawRight[i]});
    }

    // The automatic gain: up with a loud passage at once, down over seconds,
    // so a quiet video fills the picture and a crescendo still looks like one.
    if (loudest > m_ceiling)
        m_ceiling += (loudest - m_ceiling) * step(seconds, .06f);
    else
        m_ceiling = std::max(m_ceiling - 2.2f * seconds, std::max(loudest, QuietestCeiling));
    const float floor = m_ceiling - RangeDb - sensitivity;

    auto shape = [&](float decibels) {
        const float v = std::clamp((decibels - floor) / RangeDb, 0.f, 1.15f);
        return v * std::sqrt(v) * .9f; // Lifts the notes out of the floor.
    };
    auto soften = [](Spectrum &s) {
        float before = s[0];
        for (int i = 0; i < Bands; ++i) {
            const float here = s[i], after = s[std::min(i + 1, Bands - 1)];
            // Fills the gaps between notes without flattening a lone one.
            s[i] = std::max((before + 2 * here + after) * .25f, here * .93f);
            before = here;
        }
    };
    for (int i = 0; i < Bands; ++i) {
        rawLeft[i] = shape(rawLeft[i]);
        rawRight[i] = shape(rawRight[i]);
    }
    soften(rawLeft);
    soften(rawRight);

    const float rise = step(seconds, .008f + .05f * smoothness);
    const float fall = step(seconds, .06f + .38f * smoothness);
    const float afterglow = step(seconds, 1.1f);
    auto follow = [&](float &value, float target) { value += (target - value) * (target > value ? rise : fall); };
    float sum[3] = {}, count[3] = {};
    for (int i = 0; i < Bands; ++i) {
        follow(m_left[i], rawLeft[i]);
        follow(m_right[i], rawRight[i]);
        m_mono[i] = (m_left[i] + m_right[i]) * .5f;
        if (m_mono[i] >= m_peaks[i]) {
            m_peaks[i] = m_mono[i];
            m_hold[i] = 0;
        } else {
            m_hold[i] += seconds;
            const float falling = std::max(0.f, m_hold[i] - .35f);
            m_peaks[i] = std::max(m_mono[i], m_peaks[i] - falling * .9f * seconds);
        }
        m_glow[i] = std::max(m_mono[i], m_glow[i] + (m_mono[i] - m_glow[i]) * afterglow);

        const int part = m_bands[i].part;
        sum[part] += (rawLeft[i] + rawRight[i]) * .5f;
        ++count[part];
    }

    const float bassNow = sum[0] / count[0];
    m_sinceBeat += seconds;
    if (bassNow > m_bassAverage * 1.22f + .05f && m_sinceBeat > .18f) {
        m_beat = 1;
        m_sinceBeat = 0;
    } else {
        m_beat -= m_beat * step(seconds, .28f);
    }
    m_bassAverage += (bassNow - m_bassAverage) * step(seconds, .35f);

    follow(m_bass, bassNow);
    follow(m_mid, sum[1] / count[1]);
    follow(m_treble, sum[2] / count[2]);
    follow(m_level, (sum[0] + sum[1] + sum[2]) / Bands);

    float energy = 0;
    for (int i = newest; i < Window; ++i)
        energy += left[i] * left[i] + right[i] * right[i];
    m_loudness = 10 * std::log10(energy / (2 * (Window - newest)) + 1e-12f);

    updateWave(left, right, seconds);
}

void Analyzer::updateWave(const float *left, const float *right, float seconds) {
    constexpr int Shown = 1536, Search = 1400, Blur = 18;
    constexpr int First = Window - Shown - Search;

    // Starts at the steepest upward crossing of the smoothed signal, so a held
    // note stands still instead of racing across the screen.
    int start = First + Search - 1;
    float steepest = 0, smooth = 0, before = 0;
    for (int i = First - 200; i < First + Search; ++i) {
        smooth += ((left[i] + right[i]) * .5f - smooth) * .06f;
        if (i >= First && before <= 0 && smooth > 0) {
            float slope = 0;
            for (int j = 0; j < 64; ++j)
                slope += left[i + j] + right[i + j];
            if (slope > steepest) {
                steepest = slope;
                start = i;
            }
        }
        before = smooth;
    }

    float peak = 0;
    for (int i = start; i < start + Shown; ++i)
        peak = std::max({peak, std::abs(left[i]), std::abs(right[i])});
    m_wavePeak += (peak - m_wavePeak) * step(seconds, peak > m_wavePeak ? .05f : .9f);
    // Squeezed, so what plays between the drums still moves.
    auto squeeze = [&](float v) { return std::copysign(std::pow(std::min(std::abs(v), 1.f), .72f), v); };
    const float gain = .9f / std::max(m_wavePeak, .004f) * std::pow(10.f, sensitivity / 40);
    const float blend = step(seconds, .006f + .05f * smoothness);
    const float spacing = float(Shown - Blur) / Points;
    for (int i = 0; i < Points; ++i) {
        const int at = start + int(i * spacing);
        float l = 0, r = 0;
        for (int j = 0; j < Blur; ++j) {
            l += left[at + j];
            r += right[at + j];
        }
        m_waveLeft[i] += (squeeze(l / Blur * gain) - m_waveLeft[i]) * blend;
        m_waveRight[i] += (squeeze(r / Blur * gain) - m_waveRight[i]) * blend;
    }
}
