#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// A nebula: clouds of glowing gas that breathe with the music, each region with
// notes of its own. Every hit lights a new star, and the gas around it with it.

// What the backend knows of a hit; see Strikes.
float strike(int i, int part) { return texture(live, vec2((float(i * 4 + part) + 0.5) / 512.0, 0.75)).a; }

const mat2 Turn = mat2(0.80, 0.60, -0.60, 0.80);

float cloud(vec2 p, int octaves) {
    float sum = 0.0, part = 0.5;
    for (int i = 0; i < octaves; ++i) {
        sum += part * noise(p);
        p = Turn * p * 2.07 + 11.3;
        part *= 0.5;
    }
    return sum / (1.0 - 2.0 * part);
}

void main() {
    vec2 spot = place();
    if (gone())
        return;
    vec2 uv = vec2(spot.x, 1.0 - spot.y);
    float unit = min(size.x, size.y);
    vec2 p = (uv - 0.5) * size / unit;
    vec2 reach = size / unit * 0.5;
    float aspect = reach.x / reach.y;

    // The gas is folded into itself, which draws it out into veils.
    float drift = time * 0.016;
    vec2 q = p * 2.1 + vec2(drift, 0.0);
    vec2 fold = vec2(cloud(q + vec2(0.0, drift * 1.7), 3), cloud(q + vec2(5.2, 1.3 - drift * 1.4), 3));
    vec2 bent = q + 2.3 * (fold - 0.5);
    float gas = cloud(bent + vec2(1.7, 9.2 + drift), 4);
    float veil = 1.0 - abs(2.0 * noise(bent * 1.9 + 4.0) - 1.0);
    float fine = noise(q * 7.0 + fold * 4.0 + 17.0);

    // It has a shape of its own, not that of the screen.
    float ragged = length(p / reach * vec2(1.0, 1.05)) + 1.05 * (fold.x - 0.5) + 0.45 * (gas - 0.5);
    float shape = smoothstep(1.02, 0.28, ragged);
    float dense = smoothstep(0.34, 0.80, gas) * shape;

    // Which note a part of it sings.
    float tone = clamp(0.06 + 1.55 * (fold.y - 0.22) + 0.25 * (gas - 0.5), 0.03, 0.93);
    vec4 now = spectrum(tone);
    float note = mix(now.a, wave(tone).b, 0.45);
    vec3 hue = ramp(clamp(tone * 1.05, 0.0, 1.0));
    vec3 other = ramp(clamp(1.0 - tone * 0.8, 0.0, 1.0));

    vec3 glow = hue * dense * (0.30 + 1.45 * note);
    glow += mix(hue, other, 0.75) * shape * pow(veil, 7.0) * smoothstep(0.25, 0.65, gas) * (0.22 + 0.90 * note + 0.3 * mid);
    glow += other * shape * smoothstep(0.42, 0.85, fold.x) * (0.12 + 0.40 * bass);
    // The heart of it is hot, and beats with the bass.
    float heart = exp(-dot(p, p) * mix(9.0, 5.0, clamp(aspect - 1.0, 0.0, 1.0)));
    glow += mix(hue, vec3(1.0), 0.30) * heart * (0.25 + gas) * (0.10 + 0.75 * bass + 0.35 * beat) * (0.35 + 1.1 * dense);
    // Cold dust in front.
    float dust = smoothstep(0.50, 0.78, cloud(bent * 1.35 + 30.0, 2)) * smoothstep(0.2, 0.7, shape);
    glow *= (1.0 - 0.78 * dust) * (0.72 + 0.56 * fine);

    vec3 light = glow;
    // A kick, as a wave of light through the gas.
    float late = length(p) * 0.85 + 0.35 * (fold.x - 0.5) + 0.10;
    float kick = max(0.0, 0.5 * (past(0.05, late) + past(0.05, late + 0.05)) - past(0.05, late + 0.24));
    light += hue * kick * (dense + 0.35 * pow(veil, 5.0) * shape) * 1.1 * exp(-length(p) * 0.9);

    float scale = clamp(unit / 480.0, 0.7, 2.2);
    for (int i = 0; i < 16; ++i) {
        float progress = strike(i, 0);
        if (progress >= 1.0)
            continue;
        float strength = strike(i, 1), high = strike(i, 2), salt = strike(i, 3);
        float a = hash(vec2(salt, 1.0)) * 2.0 * Pi, out_ = sqrt(hash(vec2(salt, 2.0))) * mix(0.55, 0.82, high);
        vec2 to = p - vec2(cos(a), sin(a)) * out_ * reach;
        float d = length(to);
        if (d > 0.62)
            continue;
        // It flashes up at once and dims slowly.
        float life = smoothstep(0.0, 0.05, progress) * pow(1.0 - progress, 1.7);
        float big = mix(1.0, 0.42, high) * (0.55 + 0.6 * strength);
        vec3 star = ramp(clamp(high * 0.9 + 0.05, 0.0, 1.0));
        float px = d * unit / (big * scale);
        light += vec3(1.0) * exp(-px * px / 9.0) * life * 1.7;
        light += mix(star, vec3(1.0), 0.35) * exp(-px / 9.0) * life * 0.85;
        vec2 ray = abs(to) * unit / (big * scale);
        light += mix(star, vec3(1.0), 0.45) * (exp(-ray.y * 0.9) * exp(-ray.x / 26.0) + exp(-ray.x * 0.9) * exp(-ray.y / 26.0)) * life * 0.75;
        light += star * (0.12 * shape + 1.5 * dense + 0.5 * pow(veil, 5.0) * shape) * exp(-d * 9.0 / big) * life * 1.5;
    }

    // Small stars, some of them behind the gas.
    vec2 grid = p * 21.0;
    vec2 cell = floor(grid);
    if (hash(cell + 5.0) < 0.40) {
        vec2 pick = vec2(hash(cell + 23.0), hash(cell + 71.0));
        float d = length(grid - cell - 0.2 - 0.6 * pick) / 21.0 * unit;
        float own = spectrum(0.25 + 0.7 * pick.x).a;
        float wide = (0.65 + 0.6 * pick.y * pick.y + 0.5 * own) * scale;
        light += mix(ramp(pick.x), vec3(1.0), 0.55) * (0.10 + 1.3 * own * own + 0.25 * pick.y) * exp(-d * d / (wide * wide))
               * (0.7 + 0.3 * sin(time * (1.0 + 3.0 * pick.y) + pick.x * 50.0)) * (1.0 - 0.7 * dust) * smoothstep(1.5, 0.6, ragged);
    }

    emitLight(light, feather(uv, vec2(0.07, 0.10)));
}
