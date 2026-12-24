#version 440
// A veil of smoke over a plain wall
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"
void main()
{
    vec2 p = place();
    float t = time * 0.05;
    vec2 q = vec2(p.x * 0.9 + 0.35 * sin(p.y * 1.5 + t), p.y * 1.5 + t * 1.6) * zoom();
    vec2 w = vec2(noise(vec3(q * 1.3, t + seed)), noise(vec3(q * 1.3 + 4.0, t + seed))) - 0.5;
    float d = fbm(vec3(q * vec2(1.7, 0.8) + 1.9 * w, t * 0.8 + seed)), band = exp(-pow((p.x + 0.35 * w.x + 0.10 * sin(p.y * 2.0 + t)) * mix(3.2, 1.1, amount), 2.0));
    float a = smoothstep(0.36, 0.78, d) * band;
    vec3 c = mix(c1.rgb, c2.rgb, 0.35 * smoothstep(0.9, 0.0, length(p)));
    c = mix(c, c3.rgb, a * 0.85);
    show(mix(c, c4.rgb, a * a * 0.45));
}
