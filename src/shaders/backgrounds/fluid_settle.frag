#version 440
// The water after the pressure has pushed it, and how it turns
#extension GL_GOOGLE_include_directive : enable
#include "fluid_common.glsl"
layout(binding = 2) uniform sampler2D before;
void main()
{
    vec2 u = qt_TexCoord0, x = vec2(texel.x, 0.0), y = vec2(0.0, texel.y);
    vec2 r = texture(flow, u + x).xy, l = texture(flow, u - x).xy, b = texture(flow, u + y).xy, t = texture(flow, u - y).xy;
    vec2 push = 0.5 * vec2(texture(before, u + x).x - texture(before, u - x).x, texture(before, u + y).x - texture(before, u - y).x);
    fragColor = vec4(texture(flow, u).xy - push, 0.5 * (r.y - l.y - b.x + t.x), 1.0);
}
