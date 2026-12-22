#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// A total eclipse of the sun. The corona is the spectrum: the bass streams far
// out to both sides, as the corona does in quiet years of the sun, and the
// treble stands over the poles in short plumes.
void main() {
    vec2 spot = place();
    if (gone())
        return;
    vec2 uv = vec2(spot.x, 1.0 - spot.y);
    float unit = min(size.y, size.x);
    vec2 p = (uv - 0.5) * size / unit;
    // The axis of the sun leans a little, and sways.
    float lean = 0.16 + 0.05 * sin(time * 0.05);
    p = vec2(cos(lean) * p.x + sin(lean) * p.y, -sin(lean) * p.x + cos(lean) * p.y);
    float r = length(p);
    vec2 way = p / max(r, 0.0001);
    float aspect = size.x / size.y;

    const float Radius = 0.170;
    float out_ = r - Radius;
    float tone = acos(clamp(abs(way.x), 0.0, 1.0)) / (0.5 * Pi); // 0 to the sides, 1 at the poles.
    vec4 now = spectrum(tone * 0.92);
    float loud = mix(now.r, now.g, smoothstep(-0.25, 0.25, way.x));
    float glow = wave(tone * 0.92).b;

    // Streamers: long where it's loud, and to the sides where there's room.
    float wide = clamp(aspect * 0.5 - 0.30, 0.10, 0.70);
    float room = mix(0.13, wide, pow(1.0 - tone, 2.2));
    float at = max(out_, 0.0);
    // Everything leaves outward, and the structure is finer close to the sun.
    float flow = time * 0.10;
    float bend = (noise(way * 2.3 + 7.0) - 0.5) * at * 1.4;
    vec2 turned = vec2(cos(bend) * way.x - sin(bend) * way.y, sin(bend) * way.x + cos(bend) * way.y);
    float broad = noise(turned * 4.0 + vec2(flow * 0.35, 3.0));
    float fine = noise(turned * 15.0 + vec2(3.0, at * 2.2 - flow));
    float hair = noise(turned * 52.0 + vec2(at * 3.0 - flow * 1.6, 11.0));
    float strand = 0.25 + 0.85 * broad * broad + 0.55 * fine * (0.35 + broad) + 0.40 * (hair - 0.4) * fine;
    float reach = 0.022 + room * (0.10 + 0.42 * loud + 0.12 * glow) * (0.35 + 1.1 * broad);
    float streamer = exp(-at / reach) * strand;

    vec3 light = vec3(0.0);
    vec3 near_ = mix(ramp(0.35 + 0.35 * tone), vec3(1.0), 0.72);
    vec3 far_ = ramp(clamp(0.10 + 0.55 * tone + 0.9 * at, 0.0, 1.0));
    float sky = smoothstep(-0.003, 0.004, out_);
    vec3 hue = mix(near_, far_, smoothstep(0.0, 0.16, at));
    light += hue * streamer * sky * (0.65 + 0.75 * loud);
    // The inner corona is even, and breathes with the level.
    light += near_ * exp(-at * 26.0) * sky * (0.55 + 0.40 * level + 0.35 * beat);
    light += far_ * exp(-at * 5.0) * sky * 0.10 * (0.4 + level);

    // Every kick runs outward through the streamers.
    // Uneven, and faster where the streamers are long, so it isn't a ring.
    float late = at * (2.3 - 1.1 * broad) * mix(0.8, 1.5, tone) + 0.05 * fine;
    float kick = max(0.0, 0.5 * (past(0.05, late) + past(0.05, late + 0.04)) - past(0.05, late + 0.20));
    light += hue * kick * strand * strand * sky * exp(-at / (0.05 + room * 0.55)) * smoothstep(0.0, 0.05, at) * 1.3;

    // The edge: a thread of fire, and arcs of it that rise with the sound.
    float line = abs(out_) * unit;
    vec3 fire = mix(ramp(0.08), vec3(1.0), 0.18);
    float uneven = 0.45 + 0.9 * noise(way * 11.0 + time * 0.06);
    light += fire * (stroke(line, 1.6 + 1.6 * bass) * 0.9 + exp(-line * 0.22) * 0.45) * uneven;
    for (int i = 0; i < 5; ++i) {
        float n = float(i);
        float a = n * 1.2566 + 0.5 + 0.35 * sin(n * 2.7) + time * 0.012;
        vec2 foot = vec2(cos(a), sin(a));
        if (dot(way, foot) < 0.80)
            continue;
        float note = max(past(0.04 + 0.11 * n, 0.05), 0.75 * past(0.04 + 0.11 * n, 0.30));
        float tall = 0.012 + 0.060 * note;
        vec2 q = vec2(dot(p, vec2(-foot.y, foot.x)), dot(p, foot) - Radius);
        q.x += (noise(vec2(q.y * 60.0, n * 9.0 + time * 0.25)) - 0.5) * 0.012;
        // Plasma along a magnetic arch: broken up, thick at its feet, and with
        // threads of it hanging in between.
        float around = atan(q.y, q.x);
        float wisp = noise(vec2(around * 3.0 + n * 5.0, length(q) * 90.0 - time * 0.5));
        float ring = abs(length(q * vec2(1.25, 1.0)) - tall * (0.92 + 0.16 * wisp)) / tall;
        float half_ = smoothstep(-0.010, 0.006, q.y);
        float arch = exp(-ring * ring * 38.0) * (0.25 + 1.15 * wisp) + exp(-ring * 5.5) * 0.30;
        float threads = smoothstep(1.15, 0.2, length(q) / tall) * noise(vec2(q.x * 260.0 + n, q.y * 45.0 - time * 0.4)) * 0.45;
        light += mix(fire, vec3(1.0), 0.25 * wisp) * (arch + threads * note) * half_ * sky * (0.25 + 1.25 * note);
    }

    // The diamond ring: the first ray of the sun, wandering along the edge.
    float turn = 0.9 + time * 0.035;
    vec2 to = p - vec2(cos(turn), sin(turn)) * Radius;
    float d = length(to);
    float burst = 0.00042 / (d * d + 0.00035) * (0.25 + 0.45 * level + 0.95 * beat);
    float star = exp(-abs(to.x) * 190.0) * exp(-abs(to.y) * 15.0) + exp(-abs(to.y) * 190.0) * exp(-abs(to.x) * 11.0);
    float open_ = smoothstep(-0.010, 0.004, out_);
    light += mix(ramp(0.4), vec3(1.0), 0.8) * (burst + star * (0.25 + 0.85 * beat)) * mix(0.12, 1.0, open_);

    vec2 edge = min(uv, 1.0 - uv) * size / unit;
    emitLight(light, smoothstep(0.0, 0.09, min(edge.x, edge.y)));

    // The moon in front is the one thing here that really is dark.
    float moon = (1.0 - smoothstep(-0.0035, 0.0, out_)) * seen * mix(0.80, 1.0, solid);
    fragColor.a = max(fragColor.a, moon * qt_Opacity);
}
