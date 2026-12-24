#version 440
// A blurred gradient behind ribbed glass
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"
void main()
{
    vec2 p = place();
    float n = mix(30.0, 7.0, size), x = p.x * n, id = floor(x), u = fract(x) - 0.5;
    vec2 q = vec2((id + 0.5 + u * -mix(1.0, 5.5, amount)) / n, p.y);
    float a = noise(vec3(q * 1.5 + vec2(time * 0.035, 0.0), time * 0.05 + seed)), b = noise(vec3(q * 1.1 + 7.0, time * 0.045 + seed));
    float blob = smoothstep(0.62, 0.05, length(q - vec2(0.35 * sin(time * 0.05 + seed), 0.12 * cos(time * 0.06))));
    vec3 c = mix(c1.rgb, c2.rgb, smoothstep(0.2, 0.8, a));
    c = mix(c, c3.rgb, 0.85 * blob * (0.6 + 0.6 * b));
    c = mix(c, c4.rgb, 0.45 * blob * smoothstep(0.45, 0.85, b));
    show(c * (0.90 + 0.13 * cos(u * PI)) + c4.rgb * 0.035 * smoothstep(0.42, 0.5, u));
}
