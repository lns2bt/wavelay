#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// Shooting stars. Each hit in the music sends one: the bass large and slow, the
// treble small and quick. Behind them stand a few stars, each with a note of
// its own to twinkle to. Most of the video stays free.

// What the backend knows of a hit: how far it has flown, how hard and how high
// it was, and a number that is its own; see Strikes.
float strike(int i, int part) { return texture(live, vec2((float(i * 4 + part) + 0.5) / 512.0, 0.75)).a; }

void main() {
    vec2 spot = place();
    if (gone())
        return;
    vec2 uv = vec2(spot.x, 1.0 - spot.y);
    float aspect = size.x / size.y;
    vec2 p = vec2(uv.x * aspect, uv.y);
    float unit = size.y;
    float scale = clamp(unit / 480.0, 0.7, 2.2); // Lines grow with the picture.
    vec3 light = vec3(0.0);

    for (int i = 0; i < 16; ++i) {
        float progress = strike(i, 0);
        if (progress >= 1.0)
            continue;
        float strength = strike(i, 1), tone = strike(i, 2), salt = strike(i, 3);
        vec3 luck = vec3(hash(vec2(salt, 1.0)), hash(vec2(salt, 2.0)), hash(vec2(salt, 3.0)));
        // All come from about the same part of the sky, as a shower does.
        float slope = 0.36 + 0.20 * luck.z;
        vec2 way = -vec2(cos(slope), sin(slope));
        float path = mix(1.45, 0.62, tone) * (0.80 + 0.45 * luck.y);
        vec2 from = vec2(mix(0.55, aspect + 0.62, luck.x), mix(1.02, 0.62 + 0.40 * luck.y, smoothstep(0.1, 0.5, tone)));
        float flown = path * progress * (1.22 - 0.22 * progress);
        vec2 rel = p - from - way * flown;
        float behind = -dot(rel, way);
        float across = abs(rel.x * way.y - rel.y * way.x) * unit;
        if (across > 90.0 * scale || behind < -0.20 || behind > flown + 0.05)
            continue;

        float big = mix(1.0, 0.38, tone) * (0.55 + 0.6 * strength) * scale;
        float life = smoothstep(0.0, 0.07, progress) * smoothstep(1.0, 0.72, progress);
        // It flares up once before it goes out.
        float flare = exp(-pow((progress - 0.70 - 0.08 * luck.z) * 16.0, 2.0)) * strength;
        vec3 hue = ramp(clamp(tone * 0.9 + 0.05, 0.0, 1.0));
        vec3 cool = ramp(clamp(tone * 0.9 + 0.30, 0.0, 1.0));

        float trail = mix(0.62, 0.26, tone) * (0.6 + 0.6 * strength);
        float s = max(behind, 0.0) / trail;
        float on = smoothstep(-0.004, 0.004, behind) * smoothstep(0.0, 0.10, flown - behind);
        float body = exp(-s * 2.6) * on;
        // The tail thins out, and falls into grains toward its end.
        float thin = max(big * 3.4 * exp(-s * 1.5), 0.7);
        float grain = mix(1.0, smoothstep(0.35, 0.8, noise(vec2(behind * unit * 0.16 + salt * 7.0, across * 0.5))) * 1.7, smoothstep(0.15, 0.8, s));
        light += mix(vec3(1.0), hue, smoothstep(0.0, 0.35, s)) * body * exp(-across * across / (thin * thin)) * grain * life * 1.5;
        light += mix(hue, cool, smoothstep(0.1, 0.9, s)) * body * exp(-across / (big * 9.0)) * life * 0.34;
        // Sparks that stay behind and drift apart.
        float loose = noise(vec2(behind * unit * 0.42 + salt * 3.0, (rel.x * way.y - rel.y * way.x) * unit * 0.42 - progress * 3.0));
        light += cool * pow(loose, 10.0) * 5.0 * exp(-s * 1.6) * on * exp(-across / (big * (4.0 + 11.0 * s))) * life;

        float d = length(rel) * unit;
        light += vec3(1.0) * exp(-d * d / (big * big * 7.0)) * life * (1.2 + flare);
        light += mix(hue, vec3(1.0), 0.35) * exp(-d / (big * (7.0 + 9.0 * flare))) * life * (0.55 + 1.3 * flare);
    }

    // The stars behind them.
    vec2 grid = p * 13.0;
    vec2 cell = floor(grid);
    float rare = hash(cell + 5.0);
    if (rare < 0.42) {
        vec2 pick = vec2(hash(cell + 23.0), hash(cell + 71.0));
        float d = length(grid - cell - 0.2 - 0.6 * pick) / 13.0 * unit;
        float note = spectrum(0.05 + 0.9 * pick.x).a;
        float twinkle = 0.6 + 0.4 * sin(time * (1.0 + 3.0 * pick.y) + pick.x * 50.0);
        float wide = (0.8 + 0.8 * note) * scale;
        vec3 hue = mix(ramp(pick.x), vec3(1.0), 0.60);
        light += hue * (0.14 + 1.25 * note * note) * twinkle * (exp(-d * d / (wide * wide)) + 0.28 * exp(-d / (wide * 2.4)));
    }

    emitLight(light, feather(uv, vec2(0.05, 0.08)));
}
