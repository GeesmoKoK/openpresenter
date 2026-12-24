// Shared by the generated backgrounds (bg_*.frag). Every one is a function of place and time alone: nothing is played back,
// so nothing starts again, and the preview and every output show the same picture at the same moment.
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float time;        // seconds, already times the speed
    float aspect;      // width / height
    float size;        // 0..1, 0.5 = as designed
    float amount;      // 0..1: how much there is of it
    float dim;         // 0..1: darker, for the words on it
    float seed;
    vec4 c1;           // ground
    vec4 c2;
    vec4 c3;
    vec4 c4;           // light
};
const float PI = 3.14159265;

float hash(float n) { n = fract(n * 0.1031); n *= n + 33.33; return fract(n * (n + n)); }
float hash(vec2 p) { vec3 q = fract(vec3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return fract((q.x + q.y) * q.z); }
vec2 hash2(vec2 p) { vec3 q = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973)); q += dot(q, q.yzx + 33.33); return fract((q.xx + q.yz) * q.zy); }
float hash(vec3 p) { p = fract(p * 0.1031); p += dot(p, p.zyx + 31.32); return fract((p.x + p.y) * p.z); }
mat2 turn(float a) { float c = cos(a), s = sin(a); return mat2(c, s, -s, c); }

float noise(vec3 p)
{
    vec3 i = floor(p), f = fract(p);
    f = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    return mix(mix(mix(hash(i), hash(i + vec3(1, 0, 0)), f.x), mix(hash(i + vec3(0, 1, 0)), hash(i + vec3(1, 1, 0)), f.x), f.y),
               mix(mix(hash(i + vec3(0, 0, 1)), hash(i + vec3(1, 0, 1)), f.x), mix(hash(i + vec3(0, 1, 1)), hash(i + vec3(1, 1, 1)), f.x), f.y), f.z);
}
float fbm(vec3 p)
{
    float v = 0.0, a = 0.5;
    for (int i = 0; i < 5; ++i) { v += a * noise(p); p = p * 2.03 + vec3(17.1, 9.2, 3.7); p.xy = turn(0.6) * p.xy; a *= 0.5; }
    return v;
}
float soft(vec3 p) { return 0.6 * noise(p) + 0.3 * noise(p * 2.1 + 5.3) + 0.1 * noise(p * 4.3 + 11.7); }
vec3 ramp(float x)   // through the four colours
{
    x = clamp(x, 0.0, 1.0) * 3.0;
    return x < 1.0 ? mix(c1.rgb, c2.rgb, smoothstep(0.0, 1.0, x)) : x < 2.0 ? mix(c2.rgb, c3.rgb, smoothstep(0.0, 1.0, x - 1.0)) : mix(c3.rgb, c4.rgb, smoothstep(0.0, 1.0, x - 2.0));
}
vec2 place() { return (qt_TexCoord0 - 0.5) * vec2(aspect, 1.0); }          // centre 0, height 1, y down
float zoom() { return exp2((0.5 - size) * 3.0); }                          // bigger things = smaller numbers
void show(vec3 c)
{
    vec2 v = qt_TexCoord0 - 0.5;
    c *= 1.0 - 0.30 * dot(v, v);
    c *= 1.0 - 0.85 * dim;
    c += (hash(gl_FragCoord.xy + fract(time * 7.0) * 61.0) - 0.5) * 0.022;  // the grain of a film; it also leaves no steps in the gradients
    fragColor = vec4(clamp(c, 0.0, 1.0), 1.0) * qt_Opacity;
}
