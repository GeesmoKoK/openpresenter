#version 440
// Fine lines, like the contours of a map
#extension GL_GOOGLE_include_directive : enable
#include "common.glsl"
void main()
{
    vec2 p = place();
    vec3 c = mix(c1.rgb, c2.rgb, 0.55 * noise(vec3(p * 0.9, time * 0.03 + seed)) + 0.15 * (0.5 - p.y));
    float h = noise(vec3(p * 1.25 * zoom(), time * 0.035 + seed)) + 0.35 * noise(vec3(p * 2.4 * zoom() + 7.0, time * 0.04)), k = h * mix(7.0, 24.0, amount);
    float px = max(fwidth(k), 1e-4), l = smoothstep(px * 1.5, px * 0.3, abs(fract(k) - 0.5)), one = step(0.5, 1.0 - step(0.5, mod(floor(k), 5.0)));
    show(mix(c, mix(c3.rgb, c4.rgb, one), l * mix(0.32, 0.65, one) * smoothstep(0.95, 0.3, length(p) * 0.9)));
}
