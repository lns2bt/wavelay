#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

layout(binding = 3) uniform sampler2D words;

// The name of the song, coming and going in a small front of light that turns
// its letters into sparks.
void main() {
    vec2 uv = place();
    if (gone())
        return;
    // With the pulse, the words swell a little on the beat.
    uv = (uv - 0.5) / (1.0 + 0.05 * beat * pulse) + 0.5;
    // The letters blow about a little as they pass the front.
    vec2 grain = vec2(noise(qt_TexCoord0 * size / 13.0 + seed), noise(qt_TexCoord0 * size / 13.0 + seed + 31.0)) - 0.5;
    uv += grain * front * vec2(18.0, 22.0 * role) / size;
    float letter = texture(words, uv).a;

    // What's around the letters: a soft shadow that keeps them readable over
    // bright clouds, and a glow. Larger letters get more of both.
    float unit = clamp(size.y / 95.0, 0.8, 1.8);
    float near = 0.0, wide = 0.0;
    for (int i = 0; i < 8; ++i) {
        float a = float(i) * Pi / 4.0;
        vec2 way = vec2(cos(a), sin(a)) * unit / size;
        near += texture(words, uv + way * 2.0).a + texture(words, uv + way * 4.5).a * 0.7;
        if (pulse > 0.0)
            wide += texture(words, uv + way * 8.0).a + texture(words, uv + way * 13.0).a * 0.6;
    }
    near /= 8.0 * 1.7;
    wide /= 8.0 * 1.6;

    vec3 tint = ramp(0.15 + 0.7 * uv.x);
    float spark = pow(noise(qt_TexCoord0 * size / 1.7 + time * 5.0), 5.0) * front * 3.0;
    // The words are a small picture of the sound themselves: each letter lights
    // up with its own part of the spectrum, from the bass to the treble. They
    // never get darker than they can be read, only more or less colorful.
    vec4 sound = spectrum(0.04 + 0.8 * uv.x);
    float loud = clamp(max(sound.r, sound.g) * 1.1 + 0.35 * beat, 0.0, 1.0);
    vec3 calm = mix(tint, vec3(1.0), 0.80);
    vec3 lively = mix(tint, vec3(1.0), 0.30 + 0.55 * loud) * (0.90 + 0.25 * loud);
    // At the front the letters themselves break up into grains.
    float grains = smoothstep(0.25, 0.75, noise(qt_TexCoord0 * size / 1.6 + seed));
    float body = letter * seen * mix(1.0, grains, min(1.0, front * 1.2));
    vec3 light = mix(calm, lively, pulse) * body * (1.0 + 0.4 * front);
    float glow = near * mix(0.12, 0.10 + 0.55 * loud, pulse) + wide * pulse * (0.10 + 0.50 * loud + 0.45 * beat);
    light += tint * (glow * seen * (1.0 - letter) * 0.8);
    light += mix(tint, vec3(1.0), 0.35) * spark * (letter + near * 1.6);

    light = clamp(light, 0.0, 1.0);
    float alpha = max(light.r, max(light.g, light.b));
    alpha = 1.0 - (1.0 - alpha) * (1.0 - 0.80 * smoothstep(0.0, 0.7, near) * seen);
    fragColor = vec4(light, alpha) * qt_Opacity;
}
