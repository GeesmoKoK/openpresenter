#version 440
// Colour turning in dark water (see fluid_common.glsl)
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"
layout(binding = 1) uniform sampler2D dye;
void main()
{
    vec2 u = qt_TexCoord0, e = vec2(1.0) / vec2(textureSize(dye, 0));
    vec3 c = texture(dye, u).rgb;
    float x = length(texture(dye, u + vec2(e.x, 0.0)).rgb) - length(texture(dye, u - vec2(e.x, 0.0)).rgb), y = length(texture(dye, u + vec2(0.0, e.y)).rgb) - length(texture(dye, u - vec2(0.0, e.y)).rgb);
    c *= clamp(dot(normalize(vec3(x, y, 0.16)), normalize(vec3(-0.45, -0.6, 0.9))) + 0.17, 0.65, 1.2);   // a little relief
    vec3 glow = vec3(0.0);
    for (int i = 0; i < 12; ++i) { float a = float(i) * 2.4; glow += texture(dye, u + vec2(cos(a) / aspect, sin(a)) * 0.022 * sqrt(float(i) + 0.5)).rgb; }
    c += glow / 12.0 * 0.22;
    c = pow(1.0 - exp(-c * 1.5), vec3(0.62));
    show(c + c1.rgb * c1.rgb * (1.0 - max(c.r, max(c.g, c.b))));
}
