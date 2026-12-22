#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// Northern lights: three curtains, one behind the other, folded by slow noise.
// The spectrum sets how high and how bright each part burns, bass in the
// middle, left channel to the left and right channel to the right.
void main() {
    vec2 spot = place();
    if (gone())
        return;
    vec2 uv = vec2(spot.x, 1.0 - spot.y);
    float aspect = clamp(size.x / size.y, 0.6, 5.0);
    vec3 light = vec3(0.0);

    for (int i = 0; i < 3; ++i) {
        float layer = float(i);
        float near = 1.0 - layer * 0.27;
        float t = time * (0.050 + 0.017 * layer);
        // The rays lean toward a vanishing point high above, as real ones do.
        float x = (uv.x - 0.5) * (1.0 + uv.y * (0.16 + 0.1 * layer)) * aspect * (0.85 + 0.35 * layer);
        float at = x + layer * 9.7;

        // Folding the curtain bunches its rays where the fold turns.
        float fold = noise(at * 0.9 + t * 2.1) + 0.45 * noise(at * 2.3 - t * 3.0);
        float folded = at + fold * 1.25;

        float off = uv.x - 0.5;
        float tone = abs(off) * 1.85 + (fold - 0.7) * 0.09 + layer * 0.03;
        vec4 now = spectrum(tone);
        float loud = mix(now.r, now.g, smoothstep(-0.04, 0.04, off));
        loud = max(loud, wave(tone).b * 0.72);

        float ground = 0.13 + layer * 0.115 + 0.075 * sin(folded * 0.95 + t * 4.0 + layer * 2.1)
                     + 0.05 * noise(folded * 1.7 - t * 2.0);
        float above = uv.y - ground;

        // Fine rays shimmer quickly, broad ones drift.
        float fine = noise(vec2(folded * 34.0, time * 0.9 + layer * 5.0));
        float broad = noise(vec2(folded * 8.5, time * 0.28 - layer * 3.0));
        float rays = 0.22 + 1.25 * broad * broad + 0.75 * fine * fine * (0.35 + treble);

        float height = (0.040 + 0.25 * loud) * (0.55 + 0.9 * broad) * (1.0 + 0.18 * beat);
        float burn = above > 0.0 ? exp(-above / height) * smoothstep(0.0, 0.028, above) : 0.0;
        float under = exp(-abs(above) * (above > 0.0 ? 30.0 : 52.0));

        float hue = pow(clamp(above / (height * 2.5 + 0.04), 0.0, 1.0), 0.85) + layer * 0.07;
        float strength = (0.10 + 1.75 * loud * loud + 0.55 * loud) * near;
        light += ramp(hue) * burn * rays * strength * 1.9;
        light += mix(ramp(0.04), vec3(1.0), 0.16 * loud) * under * strength * (0.30 + 0.5 * rays) * 0.62;
        // A wide, faint veil ties the curtains together.
        light += ramp(0.35 + hue * 0.5) * exp(-abs(above - 0.12) * 5.0) * strength * 0.065;
    }
    emitLight(light, feather(uv, vec2(0.10, 0.16)));
}
