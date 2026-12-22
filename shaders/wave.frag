#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// The sound wave itself as a ribbon of silk: threads spun between the left and
// the right channel, twisting slowly around each other.
void main() {
    vec2 spot = place();
    if (gone())
        return;
    vec2 at = vec2(spot.x, 1.0 - spot.y) * size;
    vec2 uv = at / size;
    float x = uv.x;
    float y = at.y - size.y * 0.5;
    // Pinned at both ends, like a string.
    float pin = pow(sin(Pi * clamp(x, 0.0, 1.0)), 0.75);
    float reach = size.y * 0.42 * pin;
    float e = 2.0 / size.x;
    vec2 here = wave(x).rg, next = wave(x + e).rg;
    vec3 light = vec3(0.0);
    if (abs(y) > reach * 1.35 + 45.0) { // Nothing glows this far out.
        emitLight(light, feather(uv, vec2(0.10, 0.05)));
        return;
    }

    const int Threads = 11;
    for (int i = 0; i < Threads; ++i) {
        float k = float(i) / float(Threads - 1);
        float side = k * 2.0 - 1.0;
        float phase = x * 5.2 + time * 0.55 + k * 2.4;
        float twist = sin(phase) * (0.09 + 0.30 * mid + 0.06 * beat);
        float gain = mix(1.0, 0.42, abs(side)) * (0.62 + 0.38 * cos(x * 3.0 - time * 0.35 + k * 5.0));
        // Each thread runs a little ahead of the last, which fans the ribbon out.
        float lag = side * (0.022 + 0.012 * sin(time * 0.21 + x * 2.0));
        vec2 here_ = wave(x + lag).rg, next_ = wave(x + e + lag).rg;
        float v = mix(here_.x, here_.y, k) * gain + twist * side;
        float v2 = mix(next_.x, next_.y, k) * gain + (sin(phase + e * 5.2) * (0.09 + 0.30 * mid + 0.06 * beat)) * side;
        float slope = (v2 - v) * reach / 2.0;
        float d = curve(y - v * reach, slope);
        float middle = 1.0 - abs(side);
        vec3 tint = ramp(0.08 + 0.84 * fract(k * 0.62 + x * 0.36 + time * 0.012));
        light += tint * (stroke(d, 0.9 + middle * 1.1) * (0.30 + 0.45 * middle) + exp(-d * 0.17) * (0.045 + 0.06 * level));
    }

    // The heart of the ribbon: both channels together, nearly white.
    float v = (here.x + here.y) * 0.5, v2 = (next.x + next.y) * 0.5;
    float slope = (v2 - v) * reach / 2.0;
    float d = curve(y - v * reach, slope);
    vec3 tint = ramp(0.1 + 0.8 * x);
    light += mix(tint, vec3(1.0), 0.7) * stroke(d, 2.2) * 1.3;
    light += tint * halo(d, 13.0 + 20.0 * beat) * (0.32 + 0.75 * level);

    emitLight(light, feather(uv, vec2(0.10, 0.05)));
}
