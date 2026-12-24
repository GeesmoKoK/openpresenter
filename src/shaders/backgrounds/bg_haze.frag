#version 440
// Colours that melt into each other, out of focus
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"
void main()
{
    vec2 p = place();
    p += 0.30 * (vec2(noise(vec3(p * 1.1, time * 0.06 + seed)), noise(vec3(p * 1.1 + 6.0, time * 0.05 + seed))) - 0.5);
    vec3 c = c1.rgb;
    for (int i = 0; i < 4; ++i) {
        float f = float(i);
        vec2 at = vec2(aspect * 0.46 * sin(time * (0.045 + 0.012 * f) + f * 2.1 + seed), 0.44 * cos(time * (0.04 + 0.01 * f) + f * 1.4));
        float d = length(p - at), k = exp(-d * d * mix(7.0, 3.0, amount) * zoom());
        c = mix(c, i == 1 ? c3.rgb : i == 3 ? mix(c3.rgb, c4.rgb, 0.55) : c2.rgb, k * (i == 3 ? 0.55 : 0.8));
    }
    show(c);
}
