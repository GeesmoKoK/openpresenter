// The fluid is simulated, not painted. For every frame: fluid_move carries the water along itself and pushes it with the strokes,
// fluid_gather finds where it would pile up, fluid_press (many times) the pressure that prevents it, fluid_settle applies it,
// fluid_dye carries the colour in it and bg_fluid shows it.
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float time;
    float tick;        // seconds since the last frame
    float aspect;
    float size;
    float amount;
    float seed;
    vec2 texel;        // of the flow
    vec4 c1;
    vec4 c2;
    vec4 c3;
    vec4 c4;
};
layout(binding = 1) uniform sampler2D flow;   // xy: how it moves, in its pixels per second; z: how it turns
float hash(float n) { n = fract(n * 0.1031); n *= n + 33.33; return fract(n * (n + n)); }
// Strokes that nobody draws: each one starts somewhere, runs in a curve and ends. xy: where, z: how strong; `way`: where to
const int STROKES = 7;
vec3 stroke(int i, out vec2 way, out float id)
{
    float f = float(i), life = 5.0 + 1.1 * f, n = time / life + hash(f * 7.1 + 2.0 + seed), a = fract(n);
    id = floor(n) * 13.0 + f * 5.0 + seed;
    float turn0 = 6.2832 * hash(id + 0.5), bend = (hash(id + 2.5) - 0.5) * 5.0, t = a * life / 2.6;
    vec2 at = (vec2(hash(id + 3.5), hash(id + 4.5)) - 0.5) * vec2(aspect, 1.0) * 0.8;
    at -= 0.35 * at * vec2(1.0);                                      // most of them near the middle
    float run = turn0 + bend * t;
    way = vec2(cos(run), sin(run));
    at += abs(bend) < 0.05 ? way * 0.45 * t : 0.45 * vec2(sin(run) - sin(turn0), cos(turn0) - cos(run)) / bend;
    return vec3(at, step(t, 1.0) * sin(3.14159 * clamp(t, 0.0, 1.0)));
}
