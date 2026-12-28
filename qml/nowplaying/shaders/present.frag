#version 440

// Output pass: upscale the blurred colour field, oversaturate it like Apple
// Music does, and add a gentle vignette plus dither so text stays legible
// without visible banding in the smooth gradients.

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4  qt_Matrix;
    float qt_Opacity;
    float saturation;
};

layout(binding = 1) uniform sampler2D source;

void main()
{
    vec3 col = texture(source, qt_TexCoord0).rgb;

    float luma = dot(col, vec3(0.2125, 0.7154, 0.0721));
    col = mix(vec3(luma), col, saturation);

    // Slightly dim the edges so lyrics and controls stay readable.
    float edge = length((qt_TexCoord0 - 0.5) * vec2(0.95, 1.05));
    float vignette = 1.0 - smoothstep(0.35, 0.98, edge);
    col *= mix(0.72, 1.0, vignette);

    // A fraction of a code value of noise breaks up banding in the smooth
    // transitions without being visible as grain.
    float dither = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453);
    col += (dither - 0.5) / 255.0;

    fragColor = vec4(col * qt_Opacity, qt_Opacity);
}
