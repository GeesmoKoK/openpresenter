#version 440
// Light through a window, with the shadow of leaves on the wall
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"
float leaf(vec2 q, float w) { float k = clamp(q.y, 0.0, 1.0); float half1 = w * sin(PI * pow(k, 0.75)); return max(abs(q.x) - half1, abs(q.y - 0.5) - 0.5); }
void main()
{
    vec2 p = place();
    float wind = 0.5 * sin(time * 0.23 + seed) + 0.3 * sin(time * 0.37 + 1.0) + 0.2 * sin(time * 0.71), shade = 0.0;
    vec2 s = turn(-0.42) * p + vec2(0.05, 0.0);
    s.x += s.y * 0.18;
    float panes = 1.0;
    vec2 g = vec2(s.x + 0.60, s.y + 0.52) / vec2(0.46, 0.58), u = fract(g);
    panes = smoothstep(0.0, 0.07, u.x) * smoothstep(1.0, 0.93, u.x) * smoothstep(0.0, 0.05, u.y) * smoothstep(1.0, 0.95, u.y);
    panes *= smoothstep(-0.03, 0.03, g.x) * smoothstep(3.03, 2.97, g.x) * smoothstep(-0.03, 0.03, g.y) * smoothstep(2.03, 1.97, g.y);
    for (int b = 0; b < 3; ++b) {
        float fb = float(b), blur = 0.018 + 0.022 * fb;
        vec2 o = vec2(aspect * (0.44 - 0.33 * fb), -0.62 + 0.05 * fb);
        vec2 q = turn(0.55 - 0.32 * fb + 0.035 * wind * (1.0 + 0.3 * fb)) * (p - o) * zoom();
        q.x += 0.12 * q.y * q.y;
        shade = max(shade, smoothstep(blur, -blur, max(abs(q.x) - 0.004, abs(q.y - 0.45) - 0.5)) * 0.8);
        for (int i = 0; i < 9; ++i) {
            float f = float(i), sd = i - 2 * (i / 2) == 0 ? 1.0 : -1.0;
            if (hash(f + fb * 17.0) > 0.45 + 0.6 * amount) continue;
            vec2 r = turn(sd * (0.95 + 0.07 * sin(time * 0.6 + f * 1.7 + fb)) + 0.05 * wind) * (q - vec2(0.0, 0.08 + 0.10 * f)) / mix(0.34, 0.20, f / 8.0);
            shade = max(shade, smoothstep(blur * 3.4, -blur * 3.4, leaf(r, 0.17)));
        }
    }
    float light = panes * (1.0 - 0.80 * shade) * (0.88 + 0.12 * noise(vec3(p * 1.5, time * 0.08)));
    vec3 c = mix(c1.rgb, c2.rgb, 0.45 + 0.30 * noise(vec3(p * 0.9, 3.0)) - 0.25 * p.y);
    c = mix(c, mix(c3.rgb, c4.rgb, 0.45 - 0.5 * p.y), light * 0.72);
    show(c);
}
