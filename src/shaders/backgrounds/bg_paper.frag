#version 440
// Sheets of cut paper, each with a soft shadow on the next
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"
void main()
{
    vec2 p = turn(-0.35) * place();
    vec3 c = c1.rgb;
    for (int l = 0; l < 7; ++l) {
        float f = float(l), t = time * 0.035, x = p.x * (0.9 + 0.12 * f) * zoom();
        float edge = -0.52 + 0.165 * f + mix(0.05, 0.17, amount) * sin(x * 2.2 + f * 1.9 + t * (1.0 + 0.2 * f) + seed) + 0.05 * sin(x * 4.6 - t * 1.6 + f);
        float e = p.y - edge;
        c *= 1.0 - 0.30 * exp(min(e, 0.0) * 13.0) * step(e, 0.0);
        vec3 sheet = f < 3.0 ? mix(c1.rgb, c2.rgb, (f + 1.0) / 3.0) : mix(c2.rgb, c3.rgb, (f - 2.0) / 4.0);
        sheet = mix(sheet, c4.rgb, 0.10 * exp(-max(e, 0.0) * 130.0));
        c = mix(c, sheet, smoothstep(-0.0012, 0.0012, e));
    }
    show(c * (0.97 + 0.06 * noise(vec3(p * 90.0, 1.0))));
}
