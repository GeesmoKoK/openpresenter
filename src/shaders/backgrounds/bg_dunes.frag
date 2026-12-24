#version 440
// Long soft ridges, one behind the other, with light from the side
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"
void main()
{
    vec2 p = place();
    vec3 c = mix(c3.rgb, c2.rgb, smoothstep(-0.6, 0.35, p.y));
    for (int l = 0; l < 6; ++l) {
        float f = float(l), t = time * (0.018 + 0.006 * f), x = p.x * mix(0.55, 1.15, f / 5.0) * zoom() + f * 3.7 + seed;
        float crest = -0.30 + 0.155 * f + mix(0.10, 0.26, amount) * (noise(vec3(x + t, f, t * 0.7)) - 0.5) * 2.0 + 0.05 * sin(x * 2.1 - t * 3.0);
        float e = p.y - crest;
        float lit = exp(-max(e, 0.0) * 7.0);
        vec3 body = mix(mix(c2.rgb, c1.rgb, f / 5.0), mix(c3.rgb, c2.rgb, f / 5.0), 0.75 * lit);
        body += (c4.rgb - body) * 0.10 * exp(-max(e, 0.0) * 34.0) * (0.4 + 0.6 * noise(vec3(x * 1.5, t * 2.0, 3.0)));
        c = mix(c * (1.0 - 0.22 * exp(min(e, 0.0) * 22.0)), body, smoothstep(-0.002, 0.003, e));
    }
    show(c);
}
