#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// The moon as it stands in the sky tonight, seen from the north. Here `reveal`
// is its phase: 0 is new, a half is full.

float sea(vec2 p, vec2 at, vec2 radius) {
    vec2 d = (p - at) / radius;
    return 1.0 - smoothstep(0.45, 1.25, length(d));
}

void main() {
    const float Radius = 0.30; // Of the item; the rest is for its glow.
    vec2 p = (qt_TexCoord0 - 0.5) / Radius;
    p.y = -p.y;
    float r = length(p);
    float pixel = 1.0 / (Radius * size.x * dpr);
    float disc = smoothstep(1.0 + pixel, 1.0 - pixel, r);

    vec3 normal = vec3(p, sqrt(max(0.0, 1.0 - r * r)));
    float turn = reveal * 2.0 * Pi;
    float sun = dot(normal, vec3(sin(turn), 0.0, -cos(turn)));
    // Dust throws light back evenly, so the moon is nearly as bright at its
    // edge as in the middle, unlike a ball.
    float lit = smoothstep(-0.03, 0.10, sun) * (0.72 + 0.28 * sqrt(max(sun, 0.0)));

    // The seas, about where they are.
    vec2 q = p + (vec2(noise(p * 5.0 + 3.0), noise(p * 5.0 + 17.0)) - 0.5) * 0.16;
    float dark = sea(q, vec2(-0.28, 0.50), vec2(0.30, 0.27));      // Imbrium
    dark = max(dark, sea(q, vec2(-0.62, 0.15), vec2(0.25, 0.46))); // Procellarum
    dark = max(dark, sea(q, vec2(0.26, 0.43), vec2(0.19, 0.18)));  // Serenitatis
    dark = max(dark, sea(q, vec2(0.45, 0.13), vec2(0.24, 0.19)));  // Tranquillitatis
    dark = max(dark, sea(q, vec2(0.78, 0.28), vec2(0.09, 0.12)));  // Crisium
    dark = max(dark, sea(q, vec2(0.72, -0.10), vec2(0.13, 0.20))); // Fecunditatis
    dark = max(dark, sea(q, vec2(0.50, -0.27), vec2(0.11, 0.11))); // Nectaris
    dark = max(dark, sea(q, vec2(-0.20, -0.30), vec2(0.26, 0.19)) * 0.8); // Nubium
    dark = max(dark, sea(q, vec2(-0.58, -0.40), vec2(0.12, 0.13)));       // Humorum
    float ground = 0.93 + 0.14 * (noise(p * 9.0) - 0.5);
    ground += 0.16 * exp(-length(p - vec2(-0.10, -0.68)) * 7.0); // Tycho
    vec3 color = mix(vec3(1.0, 0.985, 0.95), vec3(0.56, 0.58, 0.63), dark * 0.85) * ground;

    vec3 light = color * lit;
    // The rest is lit by the Earth, just enough to round off the ball.
    light += vec3(0.10, 0.13, 0.19) * color * (1.0 - lit);
    light = clamp(light, 0.0, 1.0) * disc;

    float full = 0.5 - 0.5 * cos(turn);
    float outside = max(r - 1.0, 0.0);
    float rest = smoothstep(1.66, 1.2, r); // Fades out before the item ends.
    vec3 halo_ = mix(vec3(0.85, 0.90, 1.0), ramp(0.6), 0.5 * pulse) * exp(-outside * 5.0) * full * (0.16 + 0.22 * beat * pulse) * rest;
    light += halo_ * (1.0 - disc);
    float shadow = max(0.35, shade) * (1.0 - smoothstep(0.0, 0.62, outside));
    float alpha = max(max(disc * 0.96, shadow * (1.0 - disc)), max(light.r, max(light.g, light.b)));
    fragColor = vec4(light, alpha) * qt_Opacity;
}
