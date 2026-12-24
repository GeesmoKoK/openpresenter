#version 440
// A few large lights, far out of focus
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"
void main()
{
    vec2 p = place();
    vec3 c = mix(c1.rgb, c2.rgb, 0.65 * noise(vec3(p * 1.1, time * 0.04 + seed)) + 0.25 * (0.5 - p.y));
    int many = 5 + int(amount * 16.0);
    for (int i = 0; i < 21; ++i) {
        if (i >= many) break;
        float f = float(i), h = hash(f * 1.7 + 0.3), g = hash(f * 4.1 + 2.0);
        vec2 at = vec2((hash(f * 2.9 + seed + 7.0) - 0.5) * aspect * 1.25 + 0.10 * sin(time * (0.03 + 0.03 * h) + f), (g - 0.5) * 1.2 + 0.10 * cos(time * (0.035 + 0.02 * g) + f * 2.0));
        float r = mix(0.035, 0.17, h * h) / sqrt(zoom()), d = length(p - at), b = r * mix(0.12, 0.45, g);
        float breathe = 0.45 + 0.55 * pow(0.5 + 0.5 * sin(time * (0.10 + 0.10 * g) + f * 5.0), 2.0);
        c = mix(c, mix(c3.rgb, c4.rgb, g), smoothstep(r + b, r - b, d) * breathe * mix(0.34, 0.13, h));
    }
    show(c);
}
