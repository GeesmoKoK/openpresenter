#version 440
// The colour: carried by the water, thinning out slowly, with more let in along each stroke
#extension GL_GOOGLE_include_directive : enable
#include "fluid_common.glsl"
layout(binding = 2) uniform sampler2D before;
void main()
{
    vec2 u = qt_TexCoord0;
    vec3 c = texture(before, u - tick * texture(flow, u).xy * texel).rgb / (1.0 + mix(0.60, 0.10, amount) * tick);
    vec2 at = (u - 0.5) * vec2(aspect, 1.0);
    float wide = mix(0.018, 0.075, size);
    for (int i = 0; i < STROKES; ++i) {
        vec2 way; float id;
        vec3 s = stroke(i, way, id);
        vec2 d = at - s.xy;
        float h = hash(id + 6.5);
        vec3 k = h < 0.38 ? c2.rgb : h < 0.72 ? c3.rgb : c4.rgb;
        c += k * k * s.z * exp(-dot(d, d) / (wide * wide)) * 7.0 * tick;
    }
    fragColor = vec4(min(c, vec3(4.0)), 1.0);
}
