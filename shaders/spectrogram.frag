#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// The last ten seconds, now at the right and flowing to the left, lit from the
// side so loud notes stand out like ridges in silk. Silence stays clear.
void main() {
    vec2 spot = place();
    if (gone())
        return;
    vec2 uv = vec2(spot.x, 1.0 - spot.y);
    vec2 at = uv * size;
    float now = 0.93;
    float tone = (uv.y - 0.04) / 0.92;
    vec3 light = vec3(0.0);

    float age = max(now - uv.x, 0.0) / now * 9.6;
    float v = past(tone, age);
    float dt = past(tone, age + 0.05) - past(tone, max(age - 0.05, 0.0));
    float df = past(tone + 0.010, age) - past(tone - 0.010, age);

    float heat = smoothstep(0.10, 0.95, v);
    vec3 tint = ramp(tone * 0.42 + heat * 0.62);
    float relief = clamp(0.75 + 2.6 * dt - 1.9 * df, 0.15, 2.2);
    vec3 body = tint * pow(heat, 1.25) * relief * 1.45;
    body += vec3(1.0) * pow(heat, 5.0) * 0.55;
    // Contour of each ridge, where the slope turns.
    body += tint * smoothstep(0.05, 0.0, abs(df)) * smoothstep(0.35, 0.8, v) * 0.35;
    float older = smoothstep(9.6, 2.0, age);
    light += body * mix(0.12, 1.0, older) * smoothstep(now + 0.001, now - 0.002, uv.x);

    // The spectrum of this very moment, burning at the front and throwing
    // light ahead of it.
    float s = spectrum(tone).a;
    float ahead = (uv.x - now) * size.x;
    float flare = ahead > 0.0 ? exp(-ahead / (3.0 + 55.0 * s * s)) : exp(ahead / 7.0);
    light += mix(ramp(tone * 0.42 + s * 0.62), vec3(1.0), 0.35 * s) * flare * s * (1.5 + 0.7 * beat);

    emitLight(light, feather(uv, vec2(0.045, 0.06)));
}
