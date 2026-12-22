#include "moon.h"

#include <QDateTime>
#include <cmath>

// After Jean Meeus, Astronomical Algorithms, chapter 48, which is good to a
// fraction of a degree. Counting days from a new moon would be off by up to
// half a day, as the moon doesn't move evenly.
double moonPhase(const QDateTime &when) {
    const double t = (when.toMSecsSinceEpoch() / 86400000. + 2440587.5 - 2451545.) / 36525.;
    const double degree = std::acos(-1.) / 180;
    const double elongation = 297.8501921 + 445267.1114034 * t - .0018819 * t * t;
    const double d = elongation * degree;
    const double sun = (357.5291092 + 35999.0502909 * t) * degree;
    const double moon = (134.9633964 + 477198.8675055 * t + .0087414 * t * t) * degree;
    const double angle = elongation + 6.289 * std::sin(moon) - 2.100 * std::sin(sun) + 1.274 * std::sin(2 * d - moon) + .658 * std::sin(2 * d)
                         + .214 * std::sin(2 * moon) + .110 * std::sin(d);
    const double turns = angle / 360;
    return turns - std::floor(turns);
}
