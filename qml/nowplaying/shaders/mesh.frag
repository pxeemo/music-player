#version 440

// First pass of the now-playing background: the four rotating artwork layers
// of the Apple Music tvOS backdrop (modelled on amlbg's `tvos` style).
//
// The layers are composited directly in this fragment shader rather than with
// instanced geometry. Each layer is a square copy of the cover, rotated and
// (for the smaller two) orbited around the centre. The composition runs in a
// square offscreen buffer; `aspect` applies the same view correction as the
// reference so the artwork stays square once the final pass stretches the
// buffer across the window.

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4  qt_Matrix;
    float qt_Opacity;
    float time;
    float aspect;
};

layout(binding = 1) uniform sampler2D art;

const float LAYER_SCALE = 1.2;
const float ORBIT_PERIOD = 60.0;
const float TIME_SCALE = 0.5;

vec2 rotate2d(vec2 v, float a)
{
    float s = sin(a);
    float c = cos(a);
    return vec2(v.x * c - v.y * s, v.x * s + v.y * c);
}

vec3 saturateBy(vec3 c, float amount)
{
    return mix(vec3(dot(c, vec3(0.3, 0.59, 0.11))), c, amount);
}

// Inverse of the layer transform in the reference: D * V * orbit * translate
// * scale * rotate. `p` is in clip space with y pointing up.
vec2 layerUV(vec2 p, float turn, float layerX, float layerY,
             float period, bool orbits)
{
    vec2 v = vec2(-p.x, p.y);
    if (aspect >= 1.0)
        v.y /= aspect;
    else
        v.x *= aspect;

    if (orbits)
        v = rotate2d(v, -turn / ORBIT_PERIOD);

    v -= vec2(layerX, layerY) * LAYER_SCALE;
    v *= -1.0 / LAYER_SCALE;
    v = rotate2d(v, -turn / period);

    return v * 0.5 + 0.5;
}

bool insideLayer(vec2 uv)
{
    return uv.x >= 0.0 && uv.x <= 1.0
        && uv.y >= 0.0 && uv.y <= 1.0;
}

vec3 layerColor(vec2 uv)
{
    vec3 c = saturateBy(texture(art, uv).rgb, 2.5);
    return clamp(c, 0.0, 1.0);
}

void main()
{
    vec2 p = vec2(qt_TexCoord0.x * 2.0 - 1.0,
                  1.0 - qt_TexCoord0.y * 2.0);
    float turn = 6.28318530718 * time * TIME_SCALE;

    // Drawn back to front; the two rear layers are fully opaque, the two
    // orbiting layers are 75% opaque. Together they always cover the buffer.
    vec2 uv0 = layerUV(p, turn, 0.0, 0.0, 60.0, false);
    vec3 col = layerColor(uv0);

    vec2 uv1 = layerUV(p, turn, 0.875, -1.0, -45.0, false);
    if (insideLayer(uv1))
        col = layerColor(uv1);

    vec2 uv2 = layerUV(p, turn, 0.645, 0.73, -35.0, true);
    if (insideLayer(uv2))
        col = mix(col, layerColor(uv2), 0.75);

    vec2 uv3 = layerUV(p, turn, -1.25, -0.95, -35.0, true);
    if (insideLayer(uv3))
        col = mix(col, layerColor(uv3), 0.75);

    fragColor = vec4(clamp(col, 0.0, 1.0) * qt_Opacity, qt_Opacity);
}
