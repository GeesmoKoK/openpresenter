#version 440
// Transitions that bend or blend pixels (TransitionHost.qml moves whole layers for the others). Premultiplied in and out;
// either side may be transparent (a slide appearing over video).
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float progress;
    float mode;        // 1 blur 2 ripple 3 mosaic 4 page curl 5 swap 6 doorway 7 light leak
    float aspect;      // width / height
    vec2 dir;          // movement direction
};
layout(binding = 1) uniform sampler2D from;
layout(binding = 2) uniform sampler2D to;

vec4 at(sampler2D s, vec2 uv) { return uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0 ? vec4(0.0) : texture(s, uv); }
vec4 over(vec4 a, vec4 b) { return a + b * (1.0 - a.a); }

vec4 disc(sampler2D s, vec2 uv, float r)
{
    vec4 sum = texture(s, uv);
    for (int k = 1; k <= 32; ++k) {
        float d = sqrt(float(k) / 32.0) * r, g = float(k) * 2.399963;
        sum += texture(s, clamp(uv + vec2(cos(g) / aspect, sin(g)) * d, 0.0, 1.0));
    }
    return sum / 33.0;
}

// a picture shrunk to `scale` and squeezed towards the vanishing point, for swap and doorway
vec4 card(sampler2D s, vec2 uv, vec2 centre, float scale) { return at(s, (uv - centre) / scale + 0.5); }

void main()
{
    vec2 uv = qt_TexCoord0;
    float p = clamp(progress, 0.0, 1.0);
    int m = int(mode + 0.5);
    vec4 c;
    if (m == 1) {
        float r = 0.06 * sin(p * 3.14159265);
        c = mix(disc(from, uv, r), disc(to, uv, r), smoothstep(0.25, 0.75, p));
    } else if (m == 2) {
        vec2 v = (uv - 0.5) * vec2(aspect, 1.0);
        float d = length(v), a = sin(p * 3.14159265);
        vec2 off = d > 0.0 ? v / d / vec2(aspect, 1.0) * sin(d * 40.0 - p * 25.0) * 0.03 * a : vec2(0.0);
        c = mix(texture(from, clamp(uv + off, 0.0, 1.0)), texture(to, clamp(uv + off, 0.0, 1.0)), smoothstep(0.2, 0.8, p));
    } else if (m == 3) {
        float a = 1.0 - abs(2.0 * p - 1.0);
        vec2 n = vec2(aspect, 1.0) * mix(200.0, 10.0, sqrt(a));
        vec2 q = a > 0.01 ? (floor(uv * n) + 0.5) / n : uv;
        c = mix(texture(from, q), texture(to, q), smoothstep(0.4, 0.6, p));
    } else if (m == 4) {
        // the page rolls up around a cylinder whose axis moves across; x runs from the lifted edge to the far one
        vec2 d = length(dir) > 0.0 ? normalize(dir) : vec2(-1.0, 0.0);
        const float R = 0.08;
        float span = abs(d.x) + abs(d.y);
        float x = dot(uv - 0.5, -d) + span * 0.5;               // 0 at the edge the page moves to
        float axis = (1.0 - p) * (span + 2.0 * R) - R;          // from beyond the lifted edge to before the other one
        vec4 under = texture(to, uv);
        float dist = x - axis;
        if (dist > R) c = vec4(under.rgb * (1.0 - 0.35 * exp(-(dist - R) * 18.0) * step(0.001, p)), under.a); // shadow of the roll
        else {
            // flat part below the axis; above it the sheet, seen on the front and on the curled back
            float ang = dist > 0.0 ? asin(clamp(dist / R, 0.0, 1.0)) : 0.0;
            float front = dist > 0.0 ? axis + ang * R : x;
            float back = axis + (3.14159265 - ang) * R - (dist > 0.0 ? 0.0 : dist);
            vec4 f = at(from, uv - d * (front - x));
            f.rgb *= dist > 0.0 ? 1.0 - 0.4 * dist / R : 1.0;
            vec4 b = back <= span ? at(from, uv - d * (back - x)) : vec4(0.0);
            b.rgb = mix(b.rgb, vec3(b.a), 0.65) * (dist > 0.0 ? 0.75 + 0.25 * cos(ang) : 0.95);   // paler reverse side
            c = over(b, over(f, dist > 0.0 ? under : vec4(0.0)));
        }
    } else if (m == 5) {
        // both pictures step back, slide past each other and swap depth half way
        float s = sin(p * 3.14159265), k = 1.0 - 0.35 * s;
        float sx = dir.x > 0.0 ? 1.0 : -1.0;
        vec4 a = card(from, uv, vec2(0.5 + sx * 0.3 * s, 0.5), k * (p < 0.5 ? 1.0 : mix(1.0, 0.8, (p - 0.5) * 2.0)));
        vec4 b = card(to, uv, vec2(0.5 - sx * 0.3 * s, 0.5), k * (p < 0.5 ? mix(0.8, 1.0, p * 2.0) : 1.0));
        a *= 1.0 - smoothstep(0.7, 1.0, p); b *= smoothstep(0.0, 0.3, p);
        c = p < 0.5 ? over(a, b) : over(b, a);
    } else if (m == 6) {
        // the old picture opens like two doors, the new one comes forward between them
        float half_ = 0.5 * p;
        vec4 b = card(to, uv, vec2(0.5), mix(0.5, 1.0, p));
        b.rgb *= mix(0.3, 1.0, p);
        if (uv.x < 0.5 - half_) c = over(at(from, vec2(uv.x + half_, uv.y)), b);
        else if (uv.x > 0.5 + half_) c = over(at(from, vec2(uv.x - half_, uv.y)), b);
        else c = b;
    } else {
        // warm light sweeps across while the pictures dissolve below it
        c = mix(texture(from, uv), texture(to, uv), smoothstep(0.3, 0.7, p));
        float a = sin(p * 3.14159265);
        float g = exp(-pow((uv.x - mix(-0.3, 1.3, p)) * 3.0 + (uv.y - 0.5) * 0.8, 2.0)) + 0.5 * exp(-pow((uv.x - mix(1.2, -0.2, p)) * 4.0, 2.0) - pow(uv.y * 1.5, 2.0));
        vec3 light = vec3(1.0, 0.55, 0.2) * g * a * 1.2;
        c = vec4(clamp(c.rgb + light, 0.0, 1.0), max(c.a, clamp(max(light.r, max(light.g, light.b)), 0.0, 1.0)));
    }
    fragColor = c * qt_Opacity;
}
