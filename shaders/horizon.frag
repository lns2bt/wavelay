#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// The past few seconds as mountain ranges running to the horizon, the newest
// in front. Nearer ranges hide the lines behind them, but not the video.
void main() {
    vec2 spot = place();
    if (gone())
        return;
    vec2 at = vec2(spot.x, 1.0 - spot.y) * size;
    vec2 uv = at / size;
    const int Ranges = 30;
    const float Spacing = 5.0; // In rows of the history.
    float glide = fract(head / Spacing);
    vec3 light = vec3(0.0);
    float covered = -1.0; // The highest ridge so far, coming from the front.
    float foot = size.y * 0.05, skyline = size.y * 0.66;

    for (int i = 0; i < Ranges; ++i) {
        float depth = (float(i) + glide) / float(Ranges);
        float away = 1.0 / (1.0 + depth * 2.7);
        float base = foot + (skyline - foot) * (1.0 - away) * 1.37;
        // Ranges that can't reach this pixel cost nothing: every further one
        // starts higher still, and a nearer one may end below.
        if (base > at.y + 26.0)
            break;
        if (base + size.y * 0.60 * away < at.y - 26.0)
            continue;
        float x = (uv.x - 0.5) / (0.98 * mix(0.30, 1.0, away)) + 0.5;
        if (x < 0.0 || x > 1.0)
            continue;
        // Mirrored, bass in the middle, so the valley opens in perspective.
        float tone = abs(x - 0.5) * 2.0;
        float age = (float(i) + glide) * Spacing / HistoryRate;
        float reach = size.y * 0.50 * away;
        float shoulder = smoothstep(0.0, 0.14, min(x, 1.0 - x));
        float h = past(tone, age) * shoulder;
        float e = 3.0 / size.x;
        float h2 = past(abs(x + e - 0.5) * 2.0, age) * shoulder;
        float slope = (h2 - h) * reach / 3.0;
        float ridge = base + h * reach;
        float d = curve(at.y - ridge, slope);
        float visible = smoothstep(-0.8, 0.8, at.y - covered);
        float faded = pow(1.0 - depth, 1.35) * smoothstep(0.0, 0.06, depth + 0.03);
        vec3 tint = ramp(depth * 0.62 + h * 0.45);
        light += tint * visible * faded * (stroke(d, 1.0 + 1.3 * away * away) * (0.40 + 1.5 * h) + exp(-d / (3.0 + 9.0 * h * away)) * (0.05 + 0.55 * h));
        // Snow light on the peaks of the nearest ranges.
        light += vec3(1.0) * visible * faded * stroke(d, 1.6) * smoothstep(0.5, 1.0, h) * 0.6;
        covered = max(covered, ridge);
    }

    // The sun is about to come up behind the last range.
    vec2 sun = vec2((uv.x - 0.5) * size.x / size.y, uv.y - 0.735);
    float dawn = exp(-abs(sun.y) * 22.0) * exp(-sun.x * sun.x * 1.3);
    light += ramp(0.70) * dawn * (0.10 + 0.55 * bass + 0.35 * beat) * smoothstep(-1.0, 1.0, at.y - covered);

    emitLight(light, feather(uv, vec2(0.05, 0.04)));
}
