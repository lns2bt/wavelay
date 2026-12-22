#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// A soft patch of darkness behind words: even where they stand, and fading out
// around them without an edge to be seen.
void main() {
    float soft = min(size.x, size.y) * 0.46;
    vec2 out_ = max(abs(qt_TexCoord0 - 0.5) * size - (size * 0.5 - soft), 0.0) / soft;
    float far = length(out_);
    float dark = 1.0 - smoothstep(0.12, 1.0, far);
    dark *= mix(1.0, dark, 0.35);
    // Without a little noise the slow gradient would band on a projector.
    dark += (hash(gl_FragCoord.xy) - 0.5) / 128.0 * step(0.004, dark);
    fragColor = vec4(0.0, 0.0, 0.0, clamp(shade * dark, 0.0, 1.0)) * qt_Opacity;
}
