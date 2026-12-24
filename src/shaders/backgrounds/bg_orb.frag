#version 440
// One large body of light in the haze
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"
void main()
{
    vec2 p = place(), at = vec2(0.16 * sin(time * 0.035 + seed), 0.05 + 0.05 * cos(time * 0.045));
    float r = mix(0.17, 0.46, size), d = length(p - at), g = noise(vec3(p * 1.6, time * 0.05 + seed));
    vec3 c = mix(c2.rgb, c1.rgb, smoothstep(-0.55, 0.55, p.y + 0.25 * (g - 0.5)));
    c = mix(c, c3.rgb, 0.55 * exp(-max(d - r, 0.0) * mix(7.0, 2.6, amount)));
    float up = (p.y - at.y) / r;
    vec3 o = mix(c4.rgb, c3.rgb, smoothstep(-1.0, 0.35, up + 0.3 * (g - 0.5)));
    o = mix(o, mix(c2.rgb, c3.rgb, 0.25), smoothstep(0.0, 1.1, up));
    show(mix(c, o, smoothstep(r + 0.008, r - 0.03, d) * smoothstep(1.3, 0.45, up)));
}
