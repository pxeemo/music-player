#version 440

// Separable Gaussian blur for the square low-resolution backdrop buffer.
//
// Like the reference implementation this samples symmetric pairs around the
// centre and treats out-of-bounds taps as zero while keeping their weight in
// the normaliser. The resulting soft edge falloff is hidden by the overscan
// in the final warp pass.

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

// Three standard deviations for the reference sigma (50/480 of the 256 px
// buffer).
const int Radius = 80;

bool inside(vec2 uv)
{
    return uv.x >= 0.0 && uv.x <= 1.0
        && uv.y >= 0.0 && uv.y <= 1.0;
}

void main()
{
    vec2 stepUV = vec2(texelX * dirX, texelY * dirY);
    float invSigma2 = 0.5 / max(sigma * sigma, 1e-6);

    vec3 sum = texture(source, qt_TexCoord0).rgb;
    float total = 1.0;

    for (int i = 1; i <= Radius; ++i) {
        float fi = float(i);
        float w = exp(-fi * fi * invSigma2);
        vec2 uvA = qt_TexCoord0 + stepUV * fi;
        vec2 uvB = qt_TexCoord0 - stepUV * fi;

        if (inside(uvA))
            sum += texture(source, uvA).rgb * w;
        if (inside(uvB))
            sum += texture(source, uvB).rgb * w;
        total += 2.0 * w;
    }

    vec3 col = sum / total;
    fragColor = vec4(col * qt_Opacity, qt_Opacity);
}
