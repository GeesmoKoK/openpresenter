#version 440
// Media effect stack of up to 8 effects (src/app/mediaeffects.cpp lists the modes). Input and output are premultiplied.
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 texel;              // 1 / size
    vec4 modesA, modesB, amountsA, amountsB;
    vec4 c0, c1, c2, c3, c4, c5, c6, c7;
};
layout(binding = 1) uniform sampler2D source;

vec3 hue(vec3 c, float turns)
{
    float a = turns * 6.2831853, s = sin(a), k = cos(a);
    return c * k + cross(vec3(0.57735), c) * s + vec3(0.57735) * dot(vec3(0.57735), c) * (1.0 - k);
}

void main()
{
    float modes[8] = float[8](modesA.x, modesA.y, modesA.z, modesA.w, modesB.x, modesB.y, modesB.z, modesB.w);
    float amounts[8] = float[8](amountsA.x, amountsA.y, amountsA.z, amountsA.w, amountsB.x, amountsB.y, amountsB.z, amountsB.w);
    vec4 colors[8] = vec4[8](c0, c1, c2, c3, c4, c5, c6, c7);

    // 1. where to sample
    vec2 uv = qt_TexCoord0;
    for (int i = 0; i < 8; ++i) {
        int m = int(modes[i] + 0.5);
        float a = amounts[i];
        if (m == 21) { vec2 n = max(vec2(4.0), (1.0 / texel) / mix(2.0, 80.0, a)); uv = (floor(uv * n) + 0.5) / n; }
        else if (m == 22) uv.x = uv.x > 0.5 ? 1.0 - uv.x : uv.x;
        else if (m == 23) {
            vec2 p = uv - 0.5;
            float n = floor(mix(3.0, 12.0, a)), seg = 6.2831853 / n, ang = mod(atan(p.y, p.x), seg);
            uv = 0.5 + length(p) * vec2(cos(min(ang, seg - ang)), sin(min(ang, seg - ang)));
        }
    }
    vec4 t = texture(source, uv);
    // 2. neighbourhood effects
    for (int i = 0; i < 8; ++i) {
        int m = int(modes[i] + 0.5);
        float a = amounts[i];
        if (m == 20) {
            vec4 sum = t; float w = 1.0;
            for (int k = 1; k <= 48; ++k) { // golden-angle disc
                float r = sqrt(float(k) / 48.0) * a * 60.0, g = float(k) * 2.399963;
                sum += texture(source, uv + vec2(cos(g), sin(g)) * r * texel); w += 1.0;
            }
            t = sum / w;
        } else if (m == 26) {
            vec4 sum = vec4(0.0);
            for (int k = 0; k < 24; ++k) sum += texture(source, 0.5 + (uv - 0.5) * (1.0 - a * 0.4 * float(k) / 24.0));
            t = sum / 24.0;
        } else if (m == 24 || m == 25) {
            vec4 l = texture(source, uv - vec2(texel.x, 0.0)), r = texture(source, uv + vec2(texel.x, 0.0));
            vec4 u = texture(source, uv - vec2(0.0, texel.y)), d = texture(source, uv + vec2(0.0, texel.y));
            if (m == 24) t = vec4(clamp(sqrt((r.rgb - l.rgb) * (r.rgb - l.rgb) + (d.rgb - u.rgb) * (d.rgb - u.rgb)) * mix(1.0, 8.0, a), 0.0, 1.0) * t.a, t.a);
            else t.rgb = clamp(t.rgb + (4.0 * t.rgb - l.rgb - r.rgb - u.rgb - d.rgb) * a * 1.5, 0.0, t.a);
        }
    }
    // 3. colour
    vec3 c = t.a > 0.0 ? t.rgb / t.a : t.rgb;
    float alpha = t.a;
    const vec3 L = vec3(0.2126, 0.7152, 0.0722);
    for (int i = 0; i < 8; ++i) {
        int m = int(modes[i] + 0.5);
        float a = amounts[i];
        if (m == 1) c += (a - 0.5) * 2.0;
        else if (m == 2) c = (c - 0.5) * (a < 0.5 ? a * 2.0 : 1.0 + (a - 0.5) * 6.0) + 0.5;
        else if (m == 3) c = mix(vec3(dot(c, L)), c, a < 0.5 ? a * 2.0 : 1.0 + (a - 0.5) * 4.0);
        else if (m == 4) c = hue(c, a);
        else if (m == 5) c = pow(max(c, 0.0), vec3(exp2((0.5 - a) * 4.0)));
        else if (m == 6) c = mix(c, vec3(dot(c, vec3(0.393, 0.769, 0.189)), dot(c, vec3(0.349, 0.686, 0.168)), dot(c, vec3(0.272, 0.534, 0.131))), a);
        else if (m == 7) c = mix(c, vec3(dot(c, L)), a);
        else if (m == 8) c = mix(c, 1.0 - c, a);
        else if (m == 9) c = mix(c, dot(c, L) * colors[i].rgb * 1.6, a);
        else if (m == 10) { float n = mix(16.0, 2.0, a); c = floor(c * n + 0.5) / n; }
        else if (m == 11) c *= 1.0 - smoothstep(0.35, 0.95, distance(qt_TexCoord0, vec2(0.5)) * 1.3) * a;
        else if (m == 12) { // distance in chroma only, so shadows on the screen go too
            vec3 k = colors[i].rgb;
            float d = distance(c - dot(c, L), k - dot(k, L));
            alpha *= smoothstep(a * 0.8, a * 0.8 + 0.12, d);
            if (k.g > max(k.r, k.b)) c.g = min(c.g, max(c.r, c.b)); // spill
        }
        else if (m == 13) alpha *= smoothstep(a, a + 0.1, dot(c, L));
        else if (m == 14) c *= 1.0 - a * 0.7 * step(0.5, fract(qt_TexCoord0.y / texel.y / 4.0));
        c = clamp(c, 0.0, 1.0);
    }
    fragColor = vec4(c * alpha, alpha) * qt_Opacity;
}
