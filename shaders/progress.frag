#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// How far the song is: a hair of light with a spark at its tip. Here `reveal`
// is the part of the song that's over. With the pulse, what has been played
// trembles with the sound.
void main() {
    float unit = size.y / 26.0;
    float margin = 13.0 * unit;
    float x = (qt_TexCoord0.x * size.x - margin) / (size.x - 2.0 * margin);
    float tip = clamp(reveal, 0.0, 1.0);
    vec2 at = vec2((x - tip) * (size.x - 2.0 * margin), (qt_TexCoord0.y - 0.5) * size.y);

    // Still at both ends of what has been played.
    float free = smoothstep(0.0, 0.12, x) * smoothstep(0.0, 0.10, tip - x);
    float line = at.y - wave(x).r * 3.5 * unit * free * pulse;
    float inside = smoothstep(-0.004, 0.004, x) * smoothstep(1.004, 0.996, x);
    float played = smoothstep(0.7, -0.7, at.x);

    vec3 tint = ramp(x);
    float hair = stroke(abs(line), 1.6 * unit) * inside;
    float lively = 0.5 * pulse * beat;
    vec3 light = vec3(0.75) * stroke(abs(at.y), 1.1 * unit) * inside * (1.0 - played) * 0.38;
    // Brighter toward the tip, like the tail of a comet.
    float tail = exp(min(at.x, 0.0) / (46.0 * unit));
    light += mix(tint, vec3(1.0), 0.25 + 0.5 * tail) * hair * played * (0.75 + 0.25 * tail);
    light += tint * exp(-abs(line) / (2.2 * unit)) * played * inside * (0.12 + 0.30 * tail + 0.2 * lively);
    float far = length(at) / unit;
    vec3 spark = mix(ramp(tip), vec3(1.0), 0.6);
    light += vec3(1.0) * smoothstep(2.6 + lively, 1.4 + lively, far);
    light += spark * exp(-far / (2.6 + 1.6 * lively)) * (0.75 + lively);

    light = clamp(light, 0.0, 1.0);
    float alpha = max(light.r, max(light.g, light.b));
    // The same soft shadow as around the letters.
    alpha = 1.0 - (1.0 - alpha) * (1.0 - 0.45 * exp(-abs(at.y) / (2.5 * unit)) * inside);
    // Nothing reaches the edges of the item.
    float edge = smoothstep(0.0, 0.25, 0.5 - abs(qt_TexCoord0.y - 0.5));
    fragColor = vec4(light, alpha) * edge * qt_Opacity;
}
