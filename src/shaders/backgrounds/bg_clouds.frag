#version 440
// A quiet sky
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"
void main()
{
    vec2 p = place();
    float t = time * 0.012;
    vec3 c = mix(c2.rgb, c3.rgb, smoothstep(-0.6, 0.55, p.y));
    vec2 q = vec2(p.x * 1.1, p.y * 1.9) * zoom() + vec2(t * 2.2, 0.0) + seed;
    vec2 w = vec2(noise(vec3(q * 1.2, t * 1.5)), noise(vec3(q * 1.2 + 3.0, t * 1.5)));
    float d = fbm(vec3(q * 1.25 + 0.7 * w, t * 2.0)), lit = d - fbm(vec3(q * 1.25 + 0.7 * w + vec2(0.05, 0.16), t * 2.0));
    float a = smoothstep(0.62 - 0.26 * amount, 0.86 - 0.18 * amount, d);
    vec3 k = mix(mix(c2.rgb, c3.rgb, 0.65), c4.rgb, clamp(0.55 + lit * 3.2, 0.0, 1.0));
    show(mix(c, k, a * 0.85) * 0.92);
}
