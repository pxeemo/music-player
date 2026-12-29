#version 440

// Separable Gaussian blur for the background's low-resolution passes.
//
// Every pixel of the low-resolution source is sampled: leaving gaps between
// taps makes the discrete Gaussian alias into a visible grid/checker pattern
// that turns into flickering "disco" noise when the composite moves.
// `dirX`/`dirY` select the horizontal or vertical pass.

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4  qt_Matrix;
    float qt_Opacity;
    float dirX;
    float dirY;
    float texelX;
    float texelY;
    float sigma;
};

layout(binding = 1) uniform sampler2D source;

// Covers more than four standard deviations at the resolution used by
// BlurredArtwork.qml.
const int Radius = 96;

// Reflect coordinates at the texture edges. Clamping would repeat the single
// boundary texel for the entire half-kernel outside the texture, making the
// corners follow that one pixel and flicker wildly on busy artwork.
vec2 mirrorUV(vec2 uv)
{
    vec2 t = mod(abs(uv), 2.0);
    return mix(t, 2.0 - t, step(vec2(1.0), t));
}

void main()
{
    vec2 stepUV = vec2(texelX * dirX, texelY * dirY);
    float invSigma2 = 0.5 / max(sigma * sigma, 1e-6);

    vec3 sum = vec3(0.0);
    float weightSum = 0.0;
    for (int i = -Radius; i <= Radius; ++i) {
        float x = float(i);
        float w = exp(-x * x * invSigma2);
        sum += texture(source, mirrorUV(qt_TexCoord0 + stepUV * x)).rgb * w;
        weightSum += w;
    }

    vec3 col = sum / weightSum;
    fragColor = vec4(col * qt_Opacity, qt_Opacity);
}
