#version 440
// Where the water would pile up (y), and the pressure of the last frame to start from (x)
#extension GL_GOOGLE_include_directive : enable
#include "fluid_common.glsl"
layout(binding = 2) uniform sampler2D before;
void main()
{
    vec2 u = qt_TexCoord0, x = vec2(texel.x, 0.0), y = vec2(0.0, texel.y), c = texture(flow, u).xy;
    float r = texture(flow, u + x).x, l = texture(flow, u - x).x, b = texture(flow, u + y).y, t = texture(flow, u - y).y;
    if (u.x + texel.x > 1.0) r = -c.x;   // nothing leaves through the edges
    if (u.x - texel.x < 0.0) l = -c.x;
    if (u.y + texel.y > 1.0) b = -c.y;
    if (u.y - texel.y < 0.0) t = -c.y;
    fragColor = vec4(0.8 * texture(before, u).x, 0.5 * (r - l + b - t), 0.0, 1.0);
}
