#pragma once

#include <array>
#include <complex>
#include <vector>

// A radix-2 FFT of a fixed size, a power of two.
class Fft {
public:
    explicit Fft(int size);
    void run(std::vector<std::complex<float>> &data) const;
    int size() const { return m_size; }

private:
    int m_size;
    std::vector<int> m_reversed;
    std::vector<std::complex<float>> m_twiddles;
};

// Turns the latest sound into what the pictures are drawn from: a spectrum on
// a musical (logarithmic) scale, a steady waveform, and a few overall levels.
// Everything it returns is between 0 and 1, or -1 and 1 for the waveform.
class Analyzer {
public:
    static constexpr int Window = 4096; // The frames update() looks at.
    static constexpr int Bands = 160;
    static constexpr int Points = 512; // The resolution of the waveform.
    static constexpr float LowHz = 36, HighHz = 15000;

    using Spectrum = std::array<float, Bands>;
    using Wave = std::array<float, Points>;

    explicit Analyzer(float rate = 48000);

    // left and right hold Window frames, the newest last.
    void update(const float *left, const float *right, float seconds);

    float sensitivity = 0; // In dB, added to what the automatic gain picks.
    float smoothness = .5f; // 0 jumps with every hit, 1 flows.

    const Spectrum &left() const { return m_left; }
    const Spectrum &right() const { return m_right; }
    const Spectrum &mono() const { return m_mono; }
    const Spectrum &peaks() const { return m_peaks; } // Falls slowly, after a pause.
    const Spectrum &glow() const { return m_glow; } // A slow afterglow.
    const Wave &waveLeft() const { return m_waveLeft; }
    const Wave &waveRight() const { return m_waveRight; }

    float bass() const { return m_bass; }
    float mid() const { return m_mid; }
    float treble() const { return m_treble; }
    float level() const { return m_level; }
    float beat() const { return m_beat; } // Jumps to 1 on a kick and dies away.
    float loudness() const { return m_loudness; } // In dBFS, before any gain.

    static float bandFrequency(int band);

private:
    void magnitudes(const Fft &fft, const std::vector<float> &window, const float *left, const float *right,
                    std::vector<float> &outLeft, std::vector<float> &outRight);
    // Where a band sits among an FFT's bins, worked out once.
    struct Bins {
        int below, from, to; // Interpolate below..below+1; the strongest of from..to-1.
        float between;
    };
    struct Band {
        Bins fine, coarse;
        float high; // 0 takes the fine FFT, 1 the coarse one.
        float tilt; // In dB.
        int part; // 0 bass, 1 middle, 2 treble.
    };
    float bandDecibels(const std::vector<float> &fine, const std::vector<float> &coarse, const Band &band) const;
    void updateWave(const float *left, const float *right, float seconds);

    float m_rate;
    std::array<Band, Bands> m_bands;
    Fft m_fineFft{4096}, m_coarseFft{1024};
    std::vector<float> m_fineWindow, m_coarseWindow;
    std::vector<std::complex<float>> m_work;
    std::vector<float> m_fineLeft, m_fineRight, m_coarseLeft, m_coarseRight;

    Spectrum m_left{}, m_right{}, m_mono{}, m_peaks{}, m_glow{}, m_hold{};
    Wave m_waveLeft{}, m_waveRight{};
    float m_ceiling = -50; // The loudest band lately, in dB: the automatic gain.
    float m_wavePeak = .02f;
    float m_bass = 0, m_mid = 0, m_treble = 0, m_level = 0;
    float m_beat = 0, m_bassAverage = 0, m_sinceBeat = 1;
    float m_loudness = -120;
};
