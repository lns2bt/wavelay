// Shared by every picture: the uniforms, the sound, the palette, some noise,
// and the last step that turns light into a premultiplied pixel.

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float time;
    float bass;
    float mid;
    float treble;
    float level;
    float beat;
    float head;   // Where "now" is in the history, in rows.
    float shade;  // How much to darken the video behind the picture.
    float solid;  // 0 leaves light see-through, 1 makes every shape cover the video.
    float role;   // In a change of pictures: 1 comes, -1 goes; 0 the rest of the time.
    float reveal; // How far the change is, from 0 to 1.
    float kind;   // Which of the transitions it is.
    float seed;
    float dpr;    // Device pixels per pixel, so thin lines stay thin.
    vec2 size;
    vec4 color0;
    vec4 color1;
    vec4 color2;
    vec4 color3;
    vec4 color4;
    float pulse;  // How much words take part in the music.
    float swell;  // And how much with their size and glow, not only their colors.
    float travel; // How far the flight through the stars has come; faster with the bass.
};
layout(binding = 1) uniform sampler2D live;
layout(binding = 2) uniform sampler2D history;

const float HistoryRows = 512.0;
const float HistoryRate = 50.0;
const float Pi = 3.14159265;

float hash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

float noise(float x) {
    float i = floor(x), f = fract(x);
    f = f * f * (3.0 - 2.0 * f);
    return mix(hash(vec2(i, 7.1)), hash(vec2(i + 1.0, 7.1)), f);
}

float noise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x),
               mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
}

// The palette, from the low end at 0 to the high end at 1.
vec3 ramp(float t) {
    t = clamp(t, 0.0, 1.0) * 4.0;
    vec3 c = mix(color0.rgb, color1.rgb, smoothstep(0.0, 1.0, t));
    c = mix(c, color2.rgb, smoothstep(1.0, 2.0, t));
    c = mix(c, color3.rgb, smoothstep(2.0, 3.0, t));
    return mix(c, color4.rgb, smoothstep(3.0, 4.0, t));
}

// Left, right, falling peaks, both; x runs from the bass to the treble.
vec4 spectrum(float x) { return texture(live, vec2(clamp(x, 0.0, 1.0) * (511.0 / 512.0) + 0.5 / 512.0, 0.25)); }
// Left and right waveform in -1..1, and the afterglow of the spectrum.
vec4 wave(float x) { return texture(live, vec2(clamp(x, 0.0, 1.0) * (511.0 / 512.0) + 0.5 / 512.0, 0.75)); }
// The spectrum some seconds ago, up to about ten.
float past(float x, float seconds) {
    float row = (head + 0.5 - min(seconds * HistoryRate, HistoryRows - 4.0)) / HistoryRows;
    return texture(history, vec2(clamp(x, 0.0, 1.0) * (255.0 / 256.0) + 0.5 / 256.0, row)).r;
}

// A line of the given width with soft edges and a glow, from the distance to
// it, all in pixels.
float stroke(float distance, float width) { return smoothstep(width * 0.5 + 0.75 / dpr, width * 0.5 - 0.75 / dpr, distance); }
// The distance to a curve y = f(x), from the height above it and its slope.
// Far from the curve a steep slope would claim that it's near, and streaks
// would run up and down from every peak, so there the slope counts for less.
float curve(float height, float slope) {
    float h = abs(height);
    float s = min(abs(slope), 1.2 + 26.0 / (1.0 + h * 0.35));
    return h / sqrt(1.0 + s * s);
}
float halo(float distance, float radius) {
    float d = distance / radius;
    return exp(-d * 1.6) * 0.65 + 0.35 / (1.0 + d * d * 6.0);
}

// Fades to nothing toward the edges, so no picture ends in a hard cut.
float feather(vec2 uv, vec2 margin) {
    vec2 edge = min(uv, 1.0 - uv) / margin;
    vec2 s = smoothstep(vec2(0.0), vec2(1.0), edge);
    return s.x * s.y;
}

// ---- Changing pictures
//
// A front of light runs over the screen, and each pixel changes as it passes.
// Both pictures draw during a change, but each only on its own side of the
// front, so a change costs hardly more than one picture.

float seen = 1.0;  // How much of this picture shows at this pixel.
float front = 0.0; // How close the front is.

// Where in the picture this pixel is, bent a little by a passing front. Call it
// first, and stop if gone() says that nothing of this picture shows here.
vec2 place() {
    vec2 uv = qt_TexCoord0;
    if (role == 0.0)
        return uv;
    vec2 aspect = vec2(size.x / size.y, 1.0);
    vec2 push = vec2(0.0);
    float when; // At which part of the change the front gets here.
    if (kind < 0.5) {
        // A wind from the left.
        when = 0.80 * uv.x + 0.14 * noise(vec2(uv.y * 3.0, seed)) + 0.06 * noise(vec2(uv.y * 17.0, seed + 3.0));
        push = vec2(1.0, 0.0);
    } else if (kind < 1.5) {
        // A ring out of the middle.
        vec2 from = (uv - 0.5) * aspect;
        float far = length(from) / (0.5 * length(aspect));
        when = 0.90 * far + 0.10 * noise(vec2(atan(from.y, abs(from.x)) * 4.0, seed));
        push = from / max(length(from), 0.001) / aspect;
    } else if (kind < 2.5) {
        // Embers, catching here and there.
        vec2 at = uv * aspect * 3.2 + seed;
        float n = 0.55 * noise(at) + 0.30 * noise(at * 2.3 + 5.0) + 0.15 * noise(at * 5.1 + 9.0);
        when = clamp((n - 0.22) / 0.56, 0.0, 1.0);
        push = vec2(noise(at * 2.0 + 20.0), noise(at * 2.0 + 40.0)) - 0.5;
    } else {
        // Northern lights rising from below, in rays.
        float ray = 0.6 * noise(vec2(uv.x * aspect.x * 7.0, seed)) + 0.4 * noise(vec2(uv.x * aspect.x * 31.0, seed));
        when = 0.62 * (1.0 - uv.y) + 0.38 * ray;
        push = vec2(0.0, -1.0);
    }
    const float Width = 0.11;
    float past_ = mix(-1.6 * Width, 1.0 + 1.6 * Width, reveal) - when;
    float come = smoothstep(-Width, Width, past_);
    seen = role > 0.0 ? come : 1.0 - come;
    front = exp(-past_ * past_ / (Width * Width * 0.45));
    return uv + push * front * 0.030 * role;
}

bool gone() {
    if (seen > 0.003 || front > 0.02)
        return false;
    fragColor = vec4(0.0);
    return true;
}

// Light over the video: opaque only as far as it's bright, so dark parts of the
// picture leave the video alone and bright ones glow instead of covering it.
// The more solid, the more of each shape covers the video, down to its glow.
void emitLight(vec3 light, float mask) {
    light *= seen * (1.0 + 0.9 * front);
    if (role > 0.0 && front > 0.02) {
        // The front itself: a faint veil full of sparks.
        float spark = pow(noise(qt_TexCoord0 * size / 2.6 + time * 7.0), 7.0);
        light += ramp(0.5 + 0.5 * sin(seed + qt_TexCoord0.x * 3.0 + qt_TexCoord0.y * 2.0)) * front * (0.07 + 1.9 * spark);
    }
    light = 1.0 - exp(-max(light, 0.0) * 1.35);
    light *= mask;
    float bright = max(light.r, max(light.g, light.b));
    float cover = mix(bright, smoothstep(0.0, 0.30, bright), solid);
    // The color keeps some of its shading, or a solid shape would look flat.
    light *= mix(bright, cover, 0.6) / max(bright, 0.0001);
    // Slow gradients band visibly on a projector; this breaks the bands up.
    light += (hash(gl_FragCoord.xy + fract(time) * 61.0) - 0.5) / 255.0 * step(0.004, bright);
    fragColor = vec4(clamp(light, 0.0, cover), cover) * qt_Opacity;
}
