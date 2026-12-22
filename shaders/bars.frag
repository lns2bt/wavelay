#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// Glass bars standing on still water, each with a spark that rises with it and
// falls back slowly.
void main() {
    vec2 spot = place();
    if (gone())
        return;
    vec2 at = vec2(spot.x, 1.0 - spot.y) * size;
    float margin = min(size.x * 0.03, 28.0);
    float water = size.y * 0.24;
    float top = size.y * 0.97 - water;

    float count = clamp(floor((size.x - 2.0 * margin) / 17.0), 12.0, 96.0);
    float pitch = (size.x - 2.0 * margin) / count;
    float width = pitch * 0.62;
    float place = (at.x - margin) / pitch;
    float index = clamp(floor(place), 0.0, count - 1.0);
    float tone = (index + 0.5) / count;
    float across = at.x - margin - (index + 0.5) * pitch;

    vec4 now = spectrum(tone);
    float radius = width * 0.5;
    float height = max(now.a * top, radius * 0.6);
    float above = at.y - water;
    bool mirrored = above < 0.0;
    float y = mirrored ? -above * 1.55 : above;
    // The reflection wobbles, more with the bass.
    float wobble = mirrored ? sin(above * 0.42 + time * 2.6) * (0.4 + 1.6 * bass) * smoothstep(0.0, -water, above) * 2.2 : 0.0;
    float dx = across + wobble;

    // The bar as a capsule with a flat foot.
    vec2 q = vec2(abs(dx) - radius, 0.0);
    float body = y < height - radius ? q.x : length(vec2(dx, y - (height - radius))) - radius;
    float inside = smoothstep(0.75 / dpr, -0.75 / dpr, body);
    float up = clamp(y / top, 0.0, 1.0);

    vec3 tint = ramp(tone * 0.78 + up * 0.26);
    float edge = smoothstep(-radius * 0.95, 0.0, body);
    float gloss = exp(-pow((dx + radius * 0.36) / (radius * 0.26), 2.0)) * 0.30;
    vec3 light = tint * inside * (mix(0.22, 0.46, solid) + 0.95 * pow(clamp(y / height, 0.0, 1.0), 1.5) + 0.40 * edge + gloss) * (0.75 + 0.6 * now.a);
    light += vec3(1.0) * inside * smoothstep(radius * 2.6, 0.0, abs(height - y)) * 0.26 * now.a;

    // Glow around the crowns, from the smooth spectrum so neighbors blend.
    vec4 around = spectrum((at.x - margin) / (size.x - 2.0 * margin));
    float crown = y - around.a * top;
    light += ramp(tone * 0.78 + 0.18) * exp(-abs(crown) / (14.0 + 34.0 * around.a)) * around.a * (0.30 + 0.25 * beat);

    // The spark on top.
    float peak = max(now.b * top, radius * 0.6) + 5.0;
    float spark = max(abs(dx) - radius * 0.86, abs(y - peak) - 1.1);
    light += mix(tint, vec3(1.0), 0.55) * (smoothstep(0.9, -0.4, spark) * 0.95 + exp(-max(spark, 0.0) * 0.30) * 0.16)
           * smoothstep(0.015, 0.08, now.b);

    if (mirrored)
        light *= 0.42 * exp(above / water * 2.4);
    // The waterline.
    light += ramp(tone) * exp(-abs(above) * 0.55) * (0.16 + 0.6 * bass) * 0.8;

    vec2 uv = at / size;
    emitLight(light, feather(uv, vec2(margin / size.x, 0.03)));
}
