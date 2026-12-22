#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// A planet against the light, as from the station: a thin bright atmosphere,
// a corona that is the spectrum, and a sunrise wandering along the rim. A wide
// picture shows the curve of the horizon, a square one the whole globe.
void main() {
    vec2 spot = place();
    if (gone())
        return;
    vec2 uv = vec2(spot.x, 1.0 - spot.y);
    vec2 p = (uv - 0.5) * size;
    bool globe = size.x < size.y * 1.7;

    // All in fractions of unit; angles run from the bass, away to both sides.
    float unit, radius, span, longest;
    vec2 center;
    if (globe) {
        unit = min(size.x, size.y);
        radius = 0.225;
        center = vec2(0.0);
        span = Pi;
        longest = 0.215;
    } else {
        unit = size.y;
        float half_ = 0.5 * size.x / unit;
        float rise = min(0.30, half_ * 0.30); // How much the horizon curves.
        radius = (half_ * half_ + rise * rise) / (2.0 * rise);
        center = vec2(0.0, 0.0 - 0.10 - radius);
        span = asin(min(half_ / radius, 1.0)) * 0.97;
        longest = 0.44;
    }
    vec2 q = p / unit - center;
    float r = length(q);
    float angle = globe ? atan(q.x, -q.y) : atan(q.x, q.y);
    float turn = angle / span;
    float tone = min(abs(turn), 1.0);

    vec4 now = spectrum(tone * 0.96);
    // Left channel on the left, right on the right, meeting without a seam.
    float loud = mix(now.r, now.g, smoothstep(-0.02, 0.02, turn));
    loud = mix(now.a, loud, smoothstep(0.0, 0.06, tone) * smoothstep(1.0, 0.94, tone));
    float glow = wave(tone * 0.96).b;

    float rim = radius + 0.018 * bass + 0.010 * beat + 0.004 * sin(time * 0.7);
    float out_ = r - rim;
    vec3 light = vec3(0.0);
    vec3 tint = ramp(tone * 0.8);

    // The limb of the planet, and its air.
    float line = abs(out_) * unit;
    light += mix(tint, vec3(1.0), 0.65) * stroke(line, 2.0 + 1.5 * bass) * 1.2;
    light += tint * halo(line, 9.0) * (0.25 + 0.5 * glow);
    light += tint * (out_ > 0.0 ? exp(-out_ * 24.0) : exp(out_ * 46.0)) * (0.30 + 0.75 * glow);

    // The corona: fine rays, each as long as its note is loud.
    float rays = globe ? 72.0 : floor(span * radius * unit / 11.0);
    float cell = turn * rays;
    float middle = floor(cell) + 0.5;
    float place = abs(middle / rays);
    if (place <= 1.0) {
        float note = spectrum(place * 0.96).a;
        float across = abs(cell - middle) / rays * span * r * unit;
        float along = (out_ - 0.018) / (0.012 + longest * note);
        if (along > -0.05 && along < 1.1) {
            float body = smoothstep(-0.04, 0.02, along) * smoothstep(1.05, 0.55, along);
            vec3 hue = ramp(place * 0.55 + along * 0.45);
            light += hue * body * stroke(across, 2.6) * (0.45 + 1.1 * note);
            light += hue * body * exp(-across * 0.30) * 0.24 * note;
        }
    }
    if (out_ > 0.0)
        light += ramp(tone * 0.55 + 0.25) * exp(-out_ / (0.020 + longest * 0.6 * loud)) * loud * 0.55;

    // The sound wave, along the night side.
    vec2 w = wave(tone).rg;
    float ring = rim - 0.050 + mix(w.r, w.g, step(0.0, turn)) * 0.032 * smoothstep(0.0, 0.1, tone) * smoothstep(1.0, 0.9, tone);
    float d = abs(r - ring) * unit;
    light += ramp(0.85 - tone * 0.5) * (stroke(d, 1.0) * 0.55 + exp(-d * 0.22) * 0.16);

    // Sunrise.
    float sunAt = globe ? time * 0.045 + Pi : 0.72 * span * sin(time * 0.030 + 0.7);
    vec2 sun = (globe ? vec2(sin(sunAt), -cos(sunAt)) : vec2(sin(sunAt), cos(sunAt))) * rim;
    vec2 to = q - sun;
    float far = length(to);
    float burst = 0.0040 / (far * far + 0.0022) * (0.35 + 0.55 * level + 0.75 * beat);
    float star = exp(-abs(to.x) * 130.0) * exp(-abs(to.y) * 9.0) + exp(-abs(to.y) * 130.0) * exp(-abs(to.x) * 6.0);
    float day = smoothstep(-0.020, 0.006, out_);
    light += mix(ramp(0.5), vec3(1.0), 0.72) * (burst * 0.55 + star * 0.45 * (0.4 + beat)) * mix(0.10, 1.0, day);
    light += ramp(0.2) * exp(-far * 6.0) * day * (0.20 + 0.40 * level);

    // A ring leaves the planet on every beat.
    float gone = 1.0 - beat;
    float ripple = abs(out_ - 0.02 - gone * 0.24) * unit;
    light += ramp(0.3 + gone * 0.5) * exp(-ripple * 0.16) * beat * beat * 0.5;

    vec2 edge = min(uv, 1.0 - uv) * size / unit;
    emitLight(light, globe ? smoothstep(0.0, 0.06, min(edge.x, edge.y)) : feather(uv, vec2(0.10, 0.10)));
}
