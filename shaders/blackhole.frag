#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// A black hole with a disc of glowing sound around it. The light of the disc's
// far side is bent over the hole and stands above it as an arch. Bass burns at
// the inner edge, treble at the outer one. Lengths are in Schwarzschild radii.

const float Inner = 3.0;   // Closer in, nothing can circle the hole.
const float Shadow = 2.60; // How large the hole looks, from its own bending.

// The gas at a place in the disc, streaked along its way around. The inner parts
// turn faster, which would wind the streaks up without end, so two copies take
// turns, each starting anew while it can't be seen.
float gas(float r, float angle) {
    float speed = 3.4 / (r * sqrt(r)) * 1.6;
    float sum = 0.0;
    for (int i = 0; i < 2; ++i) {
        float cycle = time / 9.0 + 0.5 * float(i);
        float age = fract(cycle);
        float a = angle + speed * (age - 0.5) * 9.0 + time * 0.10;
        vec2 on = vec2(cos(a), sin(a));
        float salt = floor(cycle) * 7.0 + float(i) * 31.0;
        // Fine across the disc and long along it.
        float n = 0.50 * noise(vec2(r * 2.6 + salt, 3.0) + on * 1.7) + 0.32 * noise(vec2(r * 7.5, salt) + on * 2.6)
                + 0.18 * noise(vec2(r * 19.0, salt + 5.0) + on * 3.4);
        sum += n * (1.0 - abs(2.0 * age - 1.0));
    }
    return sum;
}

void main() {
    vec2 spot = place();
    if (gone())
        return;
    vec2 uv = vec2(spot.x, 1.0 - spot.y);
    vec2 half_ = size * 0.5;
    float unit = min(half_.y / 5.9, half_.x / 8.6); // Pixels to a radius.
    float outer = clamp(half_.x / unit - 1.0, 7.5, 10.8); // Any farther, and the arch wouldn't fit.
    vec2 p = (uv - 0.5) * size / unit;
    p.y += 0.85; // The arch stands above, so the hole sits a little low.
    float roll = 0.10 + 0.03 * sin(time * 0.043);
    p = vec2(cos(roll) * p.x + sin(roll) * p.y, -sin(roll) * p.x + cos(roll) * p.y);
    float b = max(length(p), 0.001);
    vec2 way = p / b;
    // How far above the disc we are.
    float above = 0.150 + 0.035 * sin(time * 0.031);

    // Where this ray meets the disc: the angle around the hole follows from the
    // direction, and the radius from Beloborodov's formula for bent light.
    float turn = atan(tan(above), -way.y); // More than a right angle is behind the hole.
    float c = cos(turn), s = max(sin(turn), 0.0001);
    float a = (1.0 - c) / (2.0 * (1.0 + c) + 0.00001);
    float q = b / s;
    // The same as sqrt(a² + q²) - a, without losing its digits for a large a.
    float r = q * q / (sqrt(a * a + q * q) + a);

    vec3 light = vec3(0.0);
    float burn = 0.0;
    if (r > Inner * 0.9 && r < outer * 1.05) {
        vec2 at = vec2(r * s * way.x, r * (c * cos(above) - s * way.y * sin(above)));
        float angle = atan(at.y, at.x);
        float far = (r - Inner) / (outer - Inner);
        float tone = clamp(sqrt(max(far, 0.0)) * 0.94, 0.015, 0.95);
        vec4 now = spectrum(tone);
        float note = mix(now.r, now.g, smoothstep(-2.0, 2.0, at.x));
        float glow = wave(tone).b;
        float n = gas(r, angle);
        float streak = smoothstep(0.24, 0.80, n);
        float body = smoothstep(Inner * 0.96, Inner * 1.10, r) * smoothstep(1.0, 0.45, far) * (0.30 + 0.70 * exp(-far * 2.2));
        // The side that comes toward us is brighter.
        float toward = 1.0 - 0.42 * at.x / r;
        vec3 hue = ramp(clamp(far * 1.05 + 0.25 * (n - 0.5), 0.0, 1.0));
        float heat = exp(-(r - Inner) * 1.1);
        hue = mix(hue, vec3(1.0), 0.42 * heat * (0.4 + streak) + 0.22 * streak * note);
        burn = body * toward * (0.16 + 1.35 * streak * streak) * (0.42 + 1.55 * note + 0.45 * glow);
        burn += body * toward * heat * (0.35 + 0.9 * streak) * (0.50 + 1.4 * bass + 0.7 * beat);
        // Every kick runs outward through the gas.
        float late = (r - Inner) * 0.105 + 0.10 * (n - 0.5);
        float kick = max(0.0, 0.5 * (past(0.05, late) + past(0.05, late + 0.04)) - past(0.05, late + 0.20));
        burn += body * kick * (0.25 + 1.5 * streak) * exp(-far * 1.3) * 1.5;
        light += hue * burn;
    }

    // Light that went around the hole once before it left: a thread along the
    // edge of the shadow, and under it the disc's lower side, squeezed thin.
    float edge = abs(b - Shadow * 1.012) * unit;
    float side = 1.0 - 0.38 * way.x;
    vec3 thread = mix(ramp(0.10), vec3(1.0), 0.40);
    // The disc passes in front of it.
    side *= 1.0 - 0.85 * clamp(burn, 0.0, 1.0) * step(turn, 0.5 * Pi);
    light += thread * (stroke(edge, 1.5 + 1.2 * bass) * 0.95 + exp(-edge * 0.16) * 0.30) * side * (0.50 + 0.8 * bass + 0.5 * beat);
    float under = (b - Shadow * 1.02) / 0.52;
    if (under > 0.0 && under < 1.0 && way.y < 0.25) {
        float note = spectrum(under * 0.75).a;
        light += ramp(under * 0.8) * smoothstep(0.0, 0.15, under) * smoothstep(1.0, 0.3, under) * smoothstep(0.25, -0.35, way.y)
               * side * (0.18 + 0.85 * note) * (0.5 + 0.8 * noise(vec2(under * 9.0, way.x * 5.0 + time * 0.3)));
    }

    // What the gas sheds on everything around it.
    float air = max(b - Shadow, 0.0);
    light += mix(ramp(0.12), ramp(0.45), smoothstep(0.0, 4.0, air)) * exp(-air * 1.15) * smoothstep(0.0, 0.20, air) * (0.03 + 0.15 * bass + 0.10 * beat) * (way.y > 0.0 ? mix(1.0, 0.45, smoothstep(0.0, 0.4, way.y)) : 1.0);

    vec2 rim = min(uv, 1.0 - uv) * size / min(size.x, size.y);
    emitLight(light, smoothstep(0.0, 0.10, min(rim.x, rim.y)));

    // The hole itself lets nothing through, the video least of all.
    float hole = smoothstep(Shadow, Shadow - 0.05, b) * seen * mix(0.86, 1.0, solid);
    fragColor.a = max(fragColor.a, hole * qt_Opacity);
}
