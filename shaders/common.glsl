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
    float shade;  // How much the picture darkens the video behind it.
    float dpr;    // Device pixels per pixel, so thin lines stay thin.
    vec2 size;
    vec4 color0;
    vec4 color1;
    vec4 color2;
    vec4 color3;
    vec4 color4;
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

// Light over the video: opaque only as far as it's bright, so dark parts of the
// picture leave the video alone and bright ones glow instead of covering it.
void emitLight(vec3 light, float mask) {
    light = 1.0 - exp(-max(light, 0.0) * 1.35);
    light *= mask;
    // Slow gradients band visibly on a projector; this breaks the bands up.
    light += (hash(gl_FragCoord.xy + fract(time) * 61.0) - 0.5) / 255.0 * step(0.004, max(light.r, max(light.g, light.b)));
    light = clamp(light, 0.0, 1.0);
    float alpha = max(light.r, max(light.g, light.b));
    alpha = 1.0 - (1.0 - alpha) * (1.0 - shade * mask);
    fragColor = vec4(light, alpha) * qt_Opacity;
}
