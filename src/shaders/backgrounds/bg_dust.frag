#version 440
// Specks of dust in a ray of light
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"
void main()
{
    vec2 p = place(), q0 = turn(0.55) * p;
    float ray = smoothstep(0.42, -0.02, abs(q0.x + 0.10 + 0.03 * sin(time * 0.05 + seed))) * smoothstep(0.95, -0.7, q0.y) * (0.75 + 0.35 * noise(vec3(p * 1.6 + time * 0.02, time * 0.06)));
    vec3 c = mix(c1.rgb, c2.rgb, 0.30 + 0.25 * noise(vec3(p, seed)));
    c = mix(c, c3.rgb, ray * 0.55);
    for (int l = 0; l < 5; ++l) {
        float f = float(l), cells = mix(4.0, 13.0, f / 4.0) * zoom();
        vec2 q = p * cells + vec2(0.7 * sin(time * 0.05 + f) - time * 0.03, time * (0.05 + 0.02 * f)) + f * 13.1 + seed, id = floor(q), u = fract(q) - 0.5, h = hash2(id + f * 17.0);
        if (hash(id * 2.3 + f) > 0.10 + 0.6 * amount) continue;
        float d = length(u - (h - 0.5) * 0.55 - 0.10 * vec2(sin(time * 0.3 + h.x * 60.0), cos(time * 0.25 + h.y * 60.0))), r = mix(0.03, 0.10, h.x * h.x);
        c = mix(c, c4.rgb, smoothstep(r, r * 0.2, d) * (0.10 + 0.75 * ray) * (0.4 + 0.6 * sin(time * 0.4 + h.y * 60.0) * sin(time * 0.4 + h.y * 60.0)) * 0.8);
    }
    show(c);
}
