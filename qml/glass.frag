#version 440

// The background of a popup: the blurred page under a color, with round corners.
// It is drawn without blending (see Glass.qml), so it replaces the sharp page under it.
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float radius;
    vec2 size;
    vec4 tint; // premultiplied, like the page
};
layout(binding = 1) uniform sampler2D source;

void main()
{
    vec2 corner = abs(qt_TexCoord0 * size - size / 2.0) - size / 2.0 + radius;
    if (length(max(corner, 0.0)) > radius - 0.5)
        discard;
    fragColor = (tint + texture(source, qt_TexCoord0) * (1.0 - tint.a)) * qt_Opacity;
}
