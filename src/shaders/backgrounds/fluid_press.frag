#version 440
// One step nearer to the pressure that keeps the water from piling up
#extension GL_GOOGLE_include_directive : enable
#include "fluid_common.glsl"
layout(binding = 2) uniform sampler2D before;
void main()
{
    vec2 u = qt_TexCoord0, x = vec2(texel.x, 0.0), y = vec2(0.0, texel.y);
    float pile = texture(before, u).y;
    fragColor = vec4((texture(before, u + x).x + texture(before, u - x).x + texture(before, u + y).x + texture(before, u - y).x - pile) * 0.25, pile, 0.0, 1.0);
}
