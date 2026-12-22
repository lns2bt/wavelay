#version 440
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"

// Darkness behind the picture, on its own so that it stays put while the
// pictures in front of it change.
void main() {
    fragColor = vec4(0.0, 0.0, 0.0, shade * feather(qt_TexCoord0, vec2(0.05, 0.05))) * qt_Opacity;
}
