#version 440
// The water carried along by itself, its eddies kept alive, pushed by the strokes
#extension GL_GOOGLE_include_directive : enable
#include "fluid_common.glsl"
void main()
{
    vec2 u = qt_TexCoord0, x = vec2(texel.x, 0.0), y = vec2(0.0, texel.y);
    float turning = texture(flow, u).z, r = texture(flow, u + x).z, l = texture(flow, u - x).z, b = texture(flow, u + y).z, t = texture(flow, u - y).z;
    vec2 v = texture(flow, u - tick * texture(flow, u).xy * texel).xy / (1.0 + 0.25 * tick);
    vec2 eddy = vec2(abs(b) - abs(t), abs(l) - abs(r));
    v += eddy / (length(eddy) + 1e-4) * turning * mix(6.0, 26.0, amount) * tick;
    vec2 at = (u - 0.5) * vec2(aspect, 1.0);
    float wide = mix(0.02, 0.07, size);
    for (int i = 0; i < STROKES; ++i) {
        vec2 way; float id;
        vec3 s = stroke(i, way, id);
        vec2 d = at - s.xy;
        v = mix(v, way * 90.0, min(1.0, 7.0 * tick) * s.z * exp(-dot(d, d) / (wide * wide)));
    }
    v = clamp(v, -400.0, 400.0);
    fragColor = vec4(v == v ? v : vec2(0.0), 0.0, 1.0);
}
