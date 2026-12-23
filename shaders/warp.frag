#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// A flight through the stars. The bass is the engine: the harder it pushes, the
// faster they come and the longer they're drawn out. Each has a note of its own.

// Stars at one distance from our way, in `many` directions. Seen from the ship a
// star at depth z stands at the radius off / z, so along one direction the depth
// says which star a pixel belongs to, and one look is enough for all of them.
vec3 stars(float r, float angle, float many, float off, float salt, float push, float unit) {
    float sector = floor(angle * many);
    float luck = hash(vec2(sector, salt));
    off *= 0.6 + 0.8 * luck;
    float z = off / r;
    if (z > 1.35)
        return vec3(0.0);
    float space = 0.42 + 0.35 * fract(luck * 37.0);
    float line = (z + travel + luck * 17.0) / space;
    float index = floor(line);
    float rare = hash(vec2(sector * 1.7 + index * 13.1, salt + 1.0));
    if (rare > 0.62)
        return vec3(0.0);
    vec2 pick = fract(rare * vec2(97.0, 411.0));
    // A streak from where the star is to where it was a moment ago.
    float behind = (line - index - 0.06) * space;
    float steep = r * r / off * unit; // Pixels to a step in depth.
    float trail = min(push, space * 0.86);
    float ahead = max(-behind, 0.0) * steep;
    float s = clamp(behind / max(trail, 0.0001), 0.0, 1.0);
    float past_ = max(behind - trail, 0.0) * steep;
    float side = (fract(angle * many) - 0.3 - 0.4 * pick.x) / many * 2.0 * Pi * r * unit;
    float close = smoothstep(1.35, 0.25, z);
    float wide = (0.55 + 1.5 * close * close * (0.5 + 0.8 * pick.y)) * clamp(unit / 420.0, 0.7, 2.0);
    float d2 = side * side + ahead * ahead + past_ * past_;
    if (d2 > wide * wide * 180.0)
        return vec3(0.0); // Most of the sky.
    float tone = clamp(luck * 0.9 + 0.04, 0.0, 1.0);
    float note = spectrum(tone).a;
    vec3 hue = ramp(clamp(tone + 0.18 * s, 0.0, 1.0));
    float bright = (0.30 + 1.35 * note) * close * mix(1.0, 0.10, pow(s, 0.8));
    vec3 light = mix(vec3(1.0), hue, 0.35 + 0.65 * smoothstep(0.0, 0.22, s)) * exp(-d2 / (wide * wide)) * 1.5;
    light += hue * exp(-sqrt(d2) / (wide * 2.6)) * 0.30;
    return light * bright;
}

void main() {
    vec2 spot = place();
    if (gone())
        return;
    vec2 uv = vec2(spot.x, 1.0 - spot.y);
    float unit = length(size) * 0.5; // So 1 is the corner.
    // The ship sways a little.
    vec2 ahead = vec2(sin(time * 0.11), sin(time * 0.083 + 1.0)) * vec2(0.05, 0.035) * size;
    vec2 p = ((uv - 0.5) * size - ahead) / unit;
    float r = max(length(p), 0.0008);
    float angle = fract(atan(p.y, p.x) / (2.0 * Pi) + 0.5 + time * 0.0022);
    float push = 0.006 + 0.20 * bass * bass + 0.13 * beat;

    vec3 light = vec3(0.0);
    light += stars(r, angle, 46.0, 0.10, 3.0, push, unit);
    light += stars(r, angle, 71.0, 0.17, 11.0, push, unit);
    light += stars(r, angle, 97.0, 0.27, 23.0, push, unit);
    light += stars(r, angle, 131.0, 0.40, 37.0, push, unit) * 0.9;
    light += stars(r, angle, 163.0, 0.58, 53.0, push, unit) * 0.8;

    // Veils of gas along the way, closer to a tunnel the louder it gets.
    float deep = 0.32 / (r + 0.05) + travel * 1.4;
    vec2 on = vec2(cos(angle * 2.0 * Pi), sin(angle * 2.0 * Pi));
    float veil = noise(on * 1.8 + vec2(deep * 0.35, 3.0)) * 0.45 + noise(on * 5.0 + vec2(7.0, deep * 0.55)) * 0.30 + noise(on * 21.0 + vec2(deep * 0.25, 9.0)) * 0.25;
    veil = veil * veil * smoothstep(0.30, 0.95, veil) * 1.9;
    // One note to a direction: along the way they would show as rings.
    float tone = clamp(1.5 * noise(on * 1.6 + 50.0) - 0.25, 0.02, 0.95);
    float note = mix(spectrum(tone).a, wave(tone).b, 0.5);
    light += ramp(clamp(0.25 + 0.55 * r + 0.75 * (tone - 0.45), 0.0, 1.0)) * veil * smoothstep(0.02, 0.30, r) * (0.03 + 0.34 * note + 0.12 * bass);

    // Every kick is a ring that opens from the middle and rushes past.
    float late = 0.16 * log(1.0 + r * 34.0);
    float kick = max(0.0, 0.5 * (past(0.05, late) + past(0.05, late + 0.03)) - past(0.05, late + 0.13));
    light += mix(ramp(0.2 + 0.5 * r), vec3(1.0), 0.15) * kick * (0.20 + 0.9 * veil) * smoothstep(0.01, 0.10, r) * exp(-r * 1.5) * 0.8;

    // Where we're going.
    light += mix(ramp(0.25), vec3(1.0), 0.55) * (exp(-r * r * 9000.0) * 1.2 + exp(-r * 75.0)) * (0.25 + 0.9 * bass + 0.5 * beat);
    light += ramp(0.30) * exp(-r * 13.0) * (0.03 + 0.22 * bass);

    emitLight(light, feather(uv, vec2(0.15, 0.17)));
}
