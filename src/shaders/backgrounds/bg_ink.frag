#version 440
// Ink that opens slowly in clear water
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"
void main()
{
    vec2 p = place() * 1.05 * zoom();
    float t = time * 0.035;
    vec2 w = vec2(fbm(vec3(p * 1.1, t + seed)), fbm(vec3(p * 1.1 + 5.2, t + seed))) - 0.47;
    vec2 w2 = vec2(fbm(vec3(p * 1.5 + 2.2 * w, t * 1.3)), fbm(vec3(p * 1.5 + 2.2 * w + 8.3, t * 1.2))) - 0.47;
    float v = fbm(vec3(p * 1.2 + 2.6 * w2, t + seed)), a = smoothstep(0.60 - 0.22 * amount, 0.80 - 0.10 * amount, v + 0.10 * (p.x - p.y));
    vec3 c = mix(c1.rgb, c2.rgb, 0.30 + 0.35 * noise(vec3(p * 0.8, t)));
    c = mix(c, mix(c2.rgb, c3.rgb, smoothstep(0.35, 0.75, v + w2.x)), a * 0.9);
    show(mix(c, c4.rgb, a * smoothstep(0.10, 0.34, w2.y) * 0.45));
}
