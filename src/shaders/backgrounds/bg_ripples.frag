#version 440
// Rings that open on still water
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"
void main()
{
    vec2 p = place();
    p.y *= 1.55;
    float h = 0.0, e = 0.0;
    for (int i = 0; i < 6; ++i) {
        float f = float(i), life = 15.0 + 3.0 * hash(f), n = time / life + hash(f * 3.3 + seed), turnOf = floor(n), a = fract(n);
        if (hash(vec2(f, turnOf)) > 0.35 + 0.65 * amount) continue;
        vec2 at = (hash2(vec2(f * 7.0, turnOf)) - 0.5) * vec2(aspect * 1.05, 1.3);
        float d = length(p - at), r = a * 1.25, w = 26.0 * zoom(), env = exp(-pow((d - r) * 7.0, 2.0)) * smoothstep(0.0, 0.08, a) * pow(1.0 - a, 1.5);
        h += cos((d - r) * w) * env;
        e += sin((d - r) * w) * env * dot(normalize(p - at + 1e-4), vec2(-0.55, -0.83));
    }
    vec3 c = mix(c2.rgb, c1.rgb, smoothstep(-0.9, 0.9, p.y + 0.25 * noise(vec3(p, time * 0.04))));
    c = mix(c, c3.rgb, clamp(e, 0.0, 1.0) * 0.75);
    c = mix(c, c4.rgb, pow(clamp(e, 0.0, 1.0), 3.0) * 0.6);
    show(c * (1.0 - 0.30 * clamp(-e, 0.0, 1.0)) + 0.0 * h);
}
