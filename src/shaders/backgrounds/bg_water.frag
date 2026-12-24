#version 440
// Calm water with a low light on it
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"
void main()
{
    vec2 p = place();
    float y = p.y + 0.62, z = 1.0 / y;
    vec2 q = vec2(p.x * z * 1.4, z * 2.4) * zoom();
    float t = time * 0.22, h = 0.0, a = 0.5;
    for (int i = 0; i < 4; ++i) { h += a * (noise(vec3(q * vec2(1.0, 2.2) + vec2(t * 0.25, t * 0.5), t * 0.5 + seed)) - 0.5); q = turn(0.5) * q * 1.9; a *= 0.55; }
    float slope = h * mix(0.35, 1.3, amount), path = exp(-pow((p.x + slope * 0.30) / (0.10 + 0.30 * y), 2.0));
    vec3 c = mix(c2.rgb, c1.rgb, smoothstep(0.05, 1.05, y + slope * 0.22));
    c = mix(c, c3.rgb, clamp(0.28 + slope * 0.9, 0.0, 1.0) * smoothstep(1.15, 0.1, y) * 0.75);
    c = mix(c, c4.rgb, path * smoothstep(0.02, 0.30, slope + 0.10) * smoothstep(1.2, 0.0, y) * 0.60);
    show(c);
}
