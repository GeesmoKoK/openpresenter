#version 440
// Heavy cloth that hardly moves
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"
float cloth(vec2 p, float t)
{
    p.x += 0.35 * sin(p.y * 0.9 + t * 0.30 + seed) + 0.25 * noise(vec3(p * 0.8, t * 0.12));
    return sin(p.x * 2.3 + 0.5 * sin(p.y * 0.8 - t * 0.2)) * 0.55 + sin(p.x * 4.1 + p.y * 0.7 + t * 0.17 + 1.3) * 0.22 + 0.10 * sin(p.x * 7.7 - p.y * 0.4 - t * 0.12);
}
void main()
{
    vec2 p = turn(0.28) * place() * 1.5 * zoom();
    float t = time * 0.45, e = 0.01, h = cloth(p, t);
    vec3 n = normalize(vec3(h - cloth(p + vec2(e, 0.0), t), h - cloth(p + vec2(0.0, e), t), e * mix(4.5, 1.7, amount)));
    float d = 0.5 + 0.5 * dot(n, normalize(vec3(-0.75, -0.35, 0.55)));
    vec3 c = mix(c1.rgb, c2.rgb, smoothstep(0.12, 0.72, d));
    c = mix(c, c3.rgb, smoothstep(0.62, 1.0, d) * 0.75);
    show(mix(c, c4.rgb, pow(smoothstep(0.80, 1.0, d), 3.0) * 0.28));
}
