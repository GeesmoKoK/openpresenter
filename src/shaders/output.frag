#version 440
// Output colour adjustment (gamma, black level, RGB levels, brightness, contrast) and alpha-key signal (SPEC §4.1).
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float gamma;
    float blackLevel;
    float brightness;
    float contrast;
    float mode;          // 0 = picture, 1 = straight fill, 2 = key (alpha as grey)
    vec3 levels;
};
layout(binding = 1) uniform sampler2D source;
void main()
{
    vec4 t = texture(source, qt_TexCoord0);
    if (mode > 1.5) { fragColor = vec4(vec3(t.a), 1.0) * qt_Opacity; return; }
    vec3 c = mode > 0.5 && t.a > 0.0 ? t.rgb / t.a : t.rgb;
    c = pow(max(c, 0.0), vec3(1.0 / max(gamma, 0.01)));
    c = (c * levels - 0.5) * contrast + 0.5 + brightness;
    c = blackLevel + clamp(c, 0.0, 1.0) * (1.0 - blackLevel);
    fragColor = vec4(c, 1.0) * qt_Opacity;
}
