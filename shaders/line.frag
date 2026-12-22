#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// One bright line over the whole spectrum, a veil of light below it, and its
// own past drifting up and away behind it like breath.
void main() {
    vec2 spot = place();
    if (gone())
        return;
    vec2 at = vec2(spot.x, 1.0 - spot.y) * size;
    vec2 uv = at / size;
    float foot = size.y * 0.14;
    float reach = size.y * 0.64;
    float x = (uv.x - 0.04) / 0.92;
    float pixel = 1.0 / (size.x * 0.92);
    vec3 light = vec3(0.0);

    // The past, oldest first.
    for (int i = 7; i >= 1; --i) {
        float age = float(i) * 0.13;
        float drift = float(i) * size.y * 0.026;
        float sway = sin(time * 0.5 + float(i) * 0.6) * 0.004 * float(i);
        float h = past(x + sway, age);
        float h2 = past(x + sway + pixel * 3.0, age);
        float slope = (h2 - h) * reach / 3.0;
        float d = curve(at.y - foot - drift - h * reach, slope);
        float faded = pow(1.0 - float(i) / 8.0, 1.5);
        light += ramp(x * 0.8 + float(i) * 0.045) * (stroke(d, 1.1) * 0.85 + exp(-d * 0.22) * 0.16) * faded * (0.25 + h);
    }

    float s = spectrum(x).a;
    float s2 = spectrum(x + pixel * 2.0).a, s0 = spectrum(x - pixel * 2.0).a;
    float slope = (s2 - s0) * reach / 4.0;
    float line = foot + s * reach;
    float d = curve(at.y - line, slope);
    vec3 tint = ramp(x * 0.85 + s * 0.12);

    // The veil: strongest right under the line, with faint rays in it.
    float below = line - at.y;
    if (below > 0.0 && at.y > foot * 0.3) {
        float rays = 0.75 + 0.5 * noise(vec2(uv.x * size.x * 0.018, time * 0.5));
        light += tint * exp(-below / (size.y * (0.05 + 0.17 * s))) * (0.10 + 0.95 * s) * rays * smoothstep(foot * 0.3, foot * 1.2, at.y);
    }
    float width = 2.2 + 1.6 * s;
    light += mix(tint, vec3(1.0), 0.62) * stroke(d, width) * 1.7;
    light += tint * halo(d, 10.0 + 16.0 * s + 8.0 * beat) * (0.35 + 0.75 * s);

    // Light running along the line on every beat.
    float runner = fract(time * 0.13);
    light += vec3(1.0) * exp(-pow((x - runner) * 26.0, 2.0)) * exp(-d * 0.16) * (0.12 + 0.55 * beat) * s;

    emitLight(light, feather(uv, vec2(0.07, 0.05)));
}
