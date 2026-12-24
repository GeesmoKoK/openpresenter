#version 440
// Large translucent shapes that overlap
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"
void main()
{
    vec2 p = place();
    vec3 c = mix(c1.rgb, mix(c1.rgb, c2.rgb, 0.45), smoothstep(0.6, -0.6, p.y));
    for (int i = 0; i < 6; ++i) {
        float f = float(i), h = hash(f * 3.7 + 1.0), a = f * 1.047 + time * (0.012 + 0.010 * h) + seed;
        vec2 q = turn(a) * (p - vec2(0.42 * sin(time * 0.03 + f * 1.9), 0.20 * cos(time * 0.026 + f * 2.6))) * zoom();
        q.y += 0.12;
        float d = length(q * vec2(1.55, 1.0)) - mix(0.30, 0.52, h);
        d += 0.05 * sin(q.y * 4.0 + time * 0.08 + f);
        vec3 k = i == 2 ? c4.rgb : i - 2 * (i / 2) == 0 ? c2.rgb : c3.rgb;
        float in1 = smoothstep(0.012, -0.02, d), fall = smoothstep(-0.5, 0.0, d);
        c = mix(c, k, in1 * mix(0.10, 0.40, amount) * (0.25 + 0.75 * fall));
    }
    show(c);
}
