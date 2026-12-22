#pragma once

#include <array>
#include <random>

class Analyzer;

// The hits in the music, low, middle and high, each remembered for as long as
// its shooting star flies.
class Strikes {
public:
    static constexpr int Count = 16;
    struct Strike {
        float progress = 2; // From 0 to 1; beyond that it's over.
        float strength = 0; // How hard it was, from 0 to 1.
        float tone = 0;     // From the bass at 0 to the treble at 1.
        float seed = 0;     // Makes each one fly its own way.
        float life = 1;     // In seconds.
    };

    void update(const Analyzer &analyzer, bool audible, float seconds);
    const std::array<Strike, Count> &all() const { return m_strikes; }

private:
    struct Part {
        float average = 0, since = 1;
    };
    void add(float tone, float strength);
    float chance() { return std::uniform_real_distribution<float>(0, 1)(m_random); }

    std::array<Strike, Count> m_strikes;
    Part m_mid, m_treble;
    float m_quiet = 0, m_patience = 2;
    std::mt19937 m_random{std::random_device{}()};
};
