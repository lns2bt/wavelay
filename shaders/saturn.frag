#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// A planet with rings, and the rings are the spectrum: every one is a note, the
// bass inside and the treble outside. They turn like a record, and carry around
// what they have just played.

const float Inner = 1.28, Outer = 2.42; // In radii of the planet.

void main() {
    vec2 spot = place();
    if (gone())
        return;
    vec2 uv = vec2(spot.x, 1.0 - spot.y);
    float tilt = 0.36 + 0.05 * sin(time * 0.037); // Sine of how far we look from above.
    if (size.x < size.y * 1.3)
        tilt += 0.14;
    float unit = min(size.x * 0.5 / (Outer * 1.05), size.y * 0.5 / 1.42);
    vec2 p = (uv - 0.5) * size / unit;
    float roll = 0.21;
    p = vec2(cos(roll) * p.x + sin(roll) * p.y, -sin(roll) * p.x + cos(roll) * p.y);
    const vec3 Sun = normalize(vec3(-0.62, 0.42, 0.56)); // To the right, up, and toward us.
    float upright = sqrt(1.0 - tilt * tilt);
    vec3 pole = vec3(0.0, upright, tilt);
    vec3 light = vec3(0.0);
    float body = 0.0; // Where the planet hides the video.

    // The planet, a little flat, as fast spinning ones are.
    vec2 ball = p * vec2(1.0, 1.06);
    float d = length(ball);
    float disc = smoothstep(1.0 + 0.7 / unit, 1.0 - 0.9 / unit, d);
    if (disc > 0.0) {
        vec3 n = vec3(ball, sqrt(max(0.0, 1.0 - d * d)));
        float high = dot(n, pole); // The latitude, from -1 to 1.
        vec3 east = vec3(1.0, 0.0, 0.0), front_ = cross(east, pole);
        float around = atan(dot(n, east), dot(n, front_)) + time * 0.06;
        // Drawn together toward the poles, as places on a ball are.
        vec2 on = vec2(cos(around), sin(around)) * sqrt(max(0.0, 1.0 - high * high));
        // Bands of cloud, curling where they meet.
        float curl = (noise(on * 2.6 + vec2(high * 7.0, 0.0)) - 0.5) * 0.10 + (noise(on * 7.0 + vec2(high * 23.0, 5.0)) - 0.5) * 0.035;
        float bands = noise(vec2((high + curl) * 8.5, 2.0)) * 0.62 + noise(vec2((high + curl * 1.6) * 24.0, 8.0)) * 0.38;
        float day = smoothstep(-0.10, 0.85, dot(n, Sun));
        float note = spectrum(0.03 + 0.55 * abs(high + curl)).a;
        vec3 hue = mix(ramp(0.10 + 0.50 * bands + 0.25 * abs(high)), vec3(1.0), 0.16 * bands);
        // The rings' shadow falls across it.
        float up = dot(Sun, pole);
        vec3 meets = n - Sun * (dot(n, pole) / up);
        float over = length(meets - pole * dot(meets, pole));
        float shadow = step(high * up, 0.0) * smoothstep(Inner, Inner + 0.05, over) * smoothstep(Outer, Outer - 0.08, over);
        light += hue * day * (0.30 + 0.85 * bands) * (0.62 + 0.55 * bass + 0.60 * note) * (1.0 - 0.62 * shadow) * disc;
        // Air along the edge, and a glow in the night from the rings.
        float air = pow(1.0 - n.z, 3.0);
        light += ramp(0.35) * air * (0.12 + 0.95 * day) * (0.55 + 0.7 * level + 0.5 * beat) * disc;
        light += ramp(0.05) * (1.0 - day) * (0.02 + 0.10 * bass) * (0.4 + bands) * disc;
        body = disc;
    }
    float off = max(d - 1.0, 0.0);
    light += ramp(0.30) * exp(-off * 11.0) * (1.0 - disc) * (0.10 + 0.35 * bass + 0.25 * beat) * (0.45 + 0.75 * smoothstep(-0.6, 0.8, dot(ball / max(d, 0.001), Sun.xy)));

    // The rings, seen at a slant.
    vec2 plane = vec2(p.x, p.y / tilt);
    float r = length(plane);
    if (r > Inner - 0.05 && r < Outer + 0.05 && (p.y < 0.0 || disc < 1.0)) {
        float at = (r - Inner) / (Outer - Inner);
        float tone = clamp(0.02 + 0.92 * at, 0.0, 0.95);
        // Once around takes some seconds, and what's old gives way to the new
        // at the back.
        const float Round = 4.6;
        float turn = fract(atan(plane.x, -plane.y) / (2.0 * Pi) + 0.5);
        float ago = turn * Round;
        float sung = past(tone, ago) * (1.0 - 0.45 * turn);
        float fresh = smoothstep(0.90, 1.0, turn);
        sung = mix(sung, past(tone, 0.0), fresh);
        vec4 now = spectrum(tone);
        float loud = mix(now.r, now.g, smoothstep(-0.4, 0.4, p.x));

        // Many fine ringlets, and a few gaps with nothing in them.
        float wide = unit * mix(tilt, 1.0, abs(plane.x) / r); // Pixels to a radius here.
        float grain = mix(0.5, noise(vec2(r * 150.0, 1.0)), smoothstep(100.0, 260.0, wide));
        float lines = 0.45 * noise(vec2(r * 22.0, 4.0)) + 0.30 * noise(vec2(r * 58.0, 9.0)) + 0.25 * grain;
        lines = smoothstep(0.18, 0.82, lines);
        float gaps = smoothstep(0.012, 0.030, abs(at - 0.615)) * (1.0 - 0.75 * smoothstep(0.012, 0.004, abs(at - 0.87)))
                   * (0.35 + 0.65 * smoothstep(0.16, 0.24, at));
        float sheet = smoothstep(0.0, 0.03, at) * smoothstep(1.0, 0.97, at) * gaps;
        vec3 hue = ramp(clamp(at * 1.02, 0.0, 1.0));
        float shine = (0.05 + 0.24 * lines) + (0.25 + 1.5 * lines) * (2.3 * sung * sung * sung + 0.45 * loud * loud);

        // Every kick runs outward, and lifts the light of the ringlets.
        float late = at * 0.75 + 0.03;
        float kick = max(0.0, 0.5 * (past(0.05, late) + past(0.05, late + 0.04)) - past(0.05, late + 0.18));
        shine += kick * (0.35 + 0.9 * lines) * (1.0 - 0.45 * at) * 0.95;
        // Ice that catches the light.
        float a = atan(plane.y, plane.x) - time * 0.22;
        vec2 cell = floor(vec2(r * 90.0, a * 130.0));
        float ice = step(0.965, hash(cell + 3.0)) * pow(0.5 + 0.5 * sin(time * 3.0 + hash(cell) * 60.0), 3.0);
        shine += ice * (0.15 + 1.6 * loud);
        // The planet's own shadow on them.
        vec3 where = vec3(plane.x, 0.0, 0.0) + plane.y * vec3(0.0, tilt, -upright);
        float along = dot(where, Sun);
        float beside = length(where - Sun * along);
        float dark = along < 0.0 ? smoothstep(1.03, 0.94, beside) : 0.0;
        shine *= 1.0 - 0.86 * dark;

        float shown = sheet * (p.y < 0.0 ? 1.0 : 1.0 - disc);
        // In front of the planet they cover it, as far as they're dense.
        light *= 1.0 - 0.72 * shown * disc * (0.4 + 0.6 * lines);
        light += mix(hue, vec3(1.0), 0.12 + 0.25 * lines * sung) * shine * shown * 1.15;
    }

    // Two moons, each on its own way around.
    for (int i = 0; i < 2; ++i) {
        float n = float(i);
        float a = time * (0.115 - 0.045 * n) + n * 2.4;
        vec2 moon = vec2(cos(a), sin(a) * tilt) * (i == 0 ? Outer + 0.13 : 1.99); // The second one in the gap.
        float far = length(p - moon) * unit;
        float shown = moon.y > 0.0 ? 1.0 - disc : 1.0;
        float wide = unit * (0.020 - 0.007 * n) + 0.8;
        light += mix(ramp(0.7 - 0.4 * n), vec3(1.0), 0.6) * (smoothstep(wide + 0.8, wide - 0.8, far) * 1.3 + exp(-far / (wide * 1.8)) * 0.4) * shown * (0.55 + 0.7 * treble + 0.4 * beat);
    }

    vec2 rim = min(uv, 1.0 - uv) * size / min(size.x, size.y);
    emitLight(light, smoothstep(0.0, 0.06, min(rim.x, rim.y)));
    fragColor.a = max(fragColor.a, body * seen * mix(0.80, 1.0, solid) * qt_Opacity);
}
