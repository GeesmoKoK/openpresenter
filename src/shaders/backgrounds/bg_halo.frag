#version 440
// A thin ring of light around the dark, like an eclipse
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"
void main()
{
    vec2 p = place();
    float r = mix(0.20, 0.44, size), d = length(p), a = atan(p.y, p.x), wob = 0.012 * (noise(vec3(cos(a) * 1.4, sin(a) * 1.4, time * 0.12 + seed)) - 0.5);
    float side = 0.5 + 0.5 * cos(a - time * 0.06 - seed + 1.2), e = d - r - wob;
    vec3 c = mix(c1.rgb, c2.rgb, 0.35 * smoothstep(1.0, 0.2, d) + 0.18 * noise(vec3(p * 1.5, time * 0.04)));
    float out1 = exp(-max(e, 0.0) * mix(13.0, 4.5, amount)) * step(0.0, e), in1 = exp(min(e, 0.0) * 30.0) * step(e, 0.0);
    c = mix(c, c3.rgb, (0.10 + 0.72 * side * side) * out1 + (0.05 + 0.45 * side * side) * in1);
    show(mix(c, c4.rgb, (0.10 + 0.75 * pow(side, 3.0)) * exp(-abs(e) * 85.0)));
}
