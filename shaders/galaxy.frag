#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// A spiral galaxy, seen from the side. The bass glows in its core, the treble
// sparkles at the rim, and every kick runs outward through the arms.

// How far it's tipped: 1 would be seen from above. A tall picture has room for
// more of it than a wide one.
float tilt() { return clamp(0.95 * size.y / size.x, 0.40, 0.80); }

// One layer of stars, turning with the arms. `fine` is how many fit across.
vec3 stars(vec2 q, float r, float fine, float salt, float arm, float unit) {
    vec2 grid = q * fine;
    vec2 cell = floor(grid);
    vec2 pick = vec2(hash(cell + salt), hash(cell + salt + 47.0));
    float rare = hash(cell + salt + 91.0);
    // Crowded in the arms, sparse between them, and none far out.
    float crowd = (0.16 + 0.95 * arm) * exp(-r * 1.5) * 1.6 * smoothstep(1.12, 0.75, r);
    if (rare > crowd)
        return vec3(0.0);
    vec2 off = (grid - cell - 0.22 - 0.56 * pick) / fine;
    // Back from the galaxy's plane to the screen, so that stars are round.
    float a = time * 0.045;
    off = vec2(cos(a) * off.x - sin(a) * off.y, sin(a) * off.x + cos(a) * off.y);
    off.y *= tilt();
    float d = length(off) * unit;
    float note = spectrum(clamp(r * 0.85 + 0.16 * (pick.x - 0.5), 0.02, 0.97)).a;
    float twinkle = 0.65 + 0.35 * sin(time * (1.5 + 4.0 * pick.y) + pick.x * 40.0);
    float bright = (0.22 + 1.5 * note * note) * twinkle * (0.45 + 0.9 * pick.y * pick.y);
    vec3 hue = mix(ramp(clamp(r * 0.95 + 0.25 * (pick.x - 0.5), 0.0, 1.0)), vec3(1.0), 0.35 + 0.35 * pick.y);
    float wide = 0.75 + 0.9 * pick.y * pick.y + 0.5 * note;
    return hue * bright * (exp(-d * d / (wide * wide)) * 1.25 + exp(-d / (wide * 1.6)) * 0.22);
}

void main() {
    vec2 spot = place();
    if (gone())
        return;
    vec2 uv = vec2(spot.x, 1.0 - spot.y);
    float aspect = size.x / size.y;
    // As large as fits, whether the picture is wide or tall.
    float unit = min(size.x * 0.5, size.y * 0.5 / (tilt() * 1.12)) * 0.98;
    vec2 p = (uv - 0.5) * size / unit;
    const float Roll = 0.13;
    p = vec2(cos(Roll) * p.x + sin(Roll) * p.y, -sin(Roll) * p.x + cos(Roll) * p.y);
    vec2 plane = vec2(p.x, p.y / tilt());
    float r = length(plane);
    float turn = time * 0.045;
    vec2 q = vec2(cos(turn) * plane.x + sin(turn) * plane.y, -sin(turn) * plane.x + cos(turn) * plane.y);

    vec3 light = vec3(0.0);
    float rim = smoothstep(1.12, 0.70, r);
    if (r < 1.15) {
        // Two great arms with a fainter pair between them.
        float cloud = noise(q * 5.0 + 9.0) * 0.6 + noise(q * 13.0 + 4.0) * 0.4;
        float angle = atan(q.y, q.x) + (cloud - 0.5) * 1.1;
        float wind = 2.35 * log(r + 0.05);
        float two = 0.5 + 0.5 * cos(2.0 * (angle - wind));
        float four = 0.5 + 0.5 * cos(4.0 * (angle - wind) + 1.6);
        float arm = clamp(pow(two, 2.2) + 0.28 * pow(four, 3.0), 0.0, 1.0) * smoothstep(0.03, 0.22, r);
        // Dust along the inner side of the arms.
        float dust = pow(0.5 + 0.5 * cos(2.0 * (angle - wind) + 1.05), 5.0) * smoothstep(0.10, 0.25, r) * (0.4 + cloud);

        float tone = clamp(r * 0.85, 0.02, 0.97);
        float note = spectrum(tone).a, glow = wave(tone).b;
        // Torn into clouds, the more so the farther out.
        float torn = mix(0.45 + 0.8 * cloud, smoothstep(0.38, 0.78, cloud) * 1.5, smoothstep(0.15, 0.6, r));
        float haze = arm * torn * exp(-r * 2.3) * rim;
        vec3 hue = ramp(clamp(0.12 + r * 0.85, 0.0, 1.0));
        light += hue * haze * (0.32 + 0.95 * note + 0.45 * glow);
        // Knots where stars are born, flaring with their note.
        float knot = smoothstep(0.66, 0.90, noise(q * 17.0 + 31.0)) * arm;
        light += mix(hue, ramp(0.95), 0.5) * knot * exp(-r * 1.2) * rim * (0.15 + 1.5 * note * note);

        light += stars(q, r, 30.0, 3.0, arm, unit) * 1.25;
        light += stars(q, r, 58.0, 17.0, arm, unit);
        light += stars(q * mat2(0.8, 0.6, -0.6, 0.8), r, 96.0, 29.0, arm, unit) * 0.8;

        // A kick, on its way out.
        float late = r * 1.35 + 0.16 * (cloud - 0.5);
        float kick = max(0.0, 0.5 * (past(0.05, late) + past(0.05, late + 0.04)) - past(0.05, late + 0.18));
        light += mix(hue, vec3(1.0), 0.35) * kick * (0.06 + 1.1 * arm * torn) * rim * exp(-r * 1.3) * smoothstep(0.02, 0.12, r) * 1.5;
        light *= 1.0 - 0.62 * clamp(dust, 0.0, 1.0);
    }

    // The core is a ball, not a disc, so it isn't tipped as far.
    float ball = length(p * vec2(1.0, mix(1.65, 1.0, tilt())));
    vec3 heart = mix(ramp(0.05), vec3(1.0), 0.80);
    light += heart * exp(-ball * (15.0 - 5.0 * bass)) * (1.5 + 1.6 * bass + 0.8 * beat);
    light += vec3(1.0) * exp(-ball * ball * 900.0) * (0.9 + beat);
    light += mix(ramp(0.10), vec3(1.0), 0.2) * exp(-ball * 6.5) * (0.12 + 0.50 * bass);

    vec2 edge = min(uv, 1.0 - uv) * size / unit;
    emitLight(light, smoothstep(0.0, 0.10, min(edge.x, edge.y)));
}
