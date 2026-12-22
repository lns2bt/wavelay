#include "strikes.h"

#include "analyzer.h"

#include <algorithm>
#include <cmath>

void Strikes::update(const Analyzer &analyzer, bool audible, float seconds) {
    for (Strike &strike : m_strikes)
        strike.progress = std::min(2.f, strike.progress + seconds / strike.life);
    m_quiet += seconds;

    auto hit = [seconds](Part &part, float now) {
        part.since += seconds;
        const bool struck = now > part.average * 1.25f + .05f && part.since > .24f;
        if (struck)
            part.since = 0;
        part.average += (now - part.average) * (1 - std::exp(-seconds / .35f));
        return struck;
    };
    const bool mid = hit(m_mid, analyzer.mid()), treble = hit(m_treble, analyzer.treble());
    if (!audible)
        return;
    if (analyzer.beat() == 1)
        add(.18f * chance(), .65f + .35f * analyzer.bass());
    if (mid)
        add(.32f + .28f * chance(), .35f + .5f * analyzer.mid());
    if (treble)
        add(.70f + .30f * chance(), .25f + .6f * analyzer.treble());
    // Music without hits gets one now and then.
    if (m_quiet > m_patience) {
        add(chance(), .3f + .3f * analyzer.level());
        m_patience = 1.8f + 2.5f * chance();
    }
}

void Strikes::add(float tone, float strength) {
    // One that's over makes room. When all are flying, only the bass pushes in.
    auto oldest = std::max_element(m_strikes.begin(), m_strikes.end(),
                                   [](const Strike &a, const Strike &b) { return a.progress < b.progress; });
    if (oldest->progress < 1 && tone > .2f)
        return;
    // Low ones are large and slow, high ones quick.
    *oldest = {0, std::min(strength, 1.f), tone, chance() * 100, (2.3f - 1.3f * tone) * (.85f + .3f * chance())};
    m_quiet = 0;
}
