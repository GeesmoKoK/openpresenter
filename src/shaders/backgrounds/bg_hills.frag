#version 440
// Hills in the mist, one behind the other
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"
void main()
{
    vec2 p = place();
    vec3 sky = mix(c3.rgb, c4.rgb, smoothstep(-0.55, 0.10, p.y) * 0.85), c = sky;
    vec2 sun = p - vec2(0.32, -0.17);
    c = mix(c, c4.rgb, 0.65 * smoothstep(0.088, 0.080, length(sun)) + 0.30 * exp(-length(sun) * 6.0));
    for (int l = 0; l < 5; ++l) {
        float f = float(l), k = f / 4.0, x = p.x * mix(1.5, 0.75, k) * zoom() + time * mix(0.003, 0.012, k) + f * 9.1 + seed;
        float top = mix(0.02, 0.36, k) - mix(0.12, 0.34, amount) * (fbm(vec3(x * 1.4, f, 0.0)) - 0.42);
        float e = p.y - top, mist = smoothstep(0.0, 0.30, e) * (0.65 + 0.5 * noise(vec3(p.x * 1.5 - time * 0.03, p.y * 3.0, time * 0.05 + f)));
        vec3 hill = mix(mix(c3.rgb, c2.rgb, 0.35 + 0.35 * k), c1.rgb, k * k * 0.95);
        c = mix(c, mix(hill, sky, clamp(mist * (1.0 - k) * 0.85, 0.0, 1.0)), smoothstep(-0.0015, 0.0025, e));
    }
    show(c * 0.86);
}
