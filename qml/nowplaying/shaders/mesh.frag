#version 440

// First pass of the now-playing background, modelled on Apple Music's
// fullscreen visualiser as documented by Aadish Verma.
//
// Four square copies of the cover art are stacked (125%, 80%, 50% and 25% of
// the viewport's longer edge). The two smaller copies orbit the centre while
// every copy rotates at its own speed. The composited stack is then twisted
// around the centre: a point within `radius` of the centre is rotated by an
// angle that grows quadratically towards the middle, which turns the
// overlapping covers into slowly flowing colour shapes.
//
// This pass runs at a reduced resolution because the following blur passes
// remove anything but the broad colour structure.

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4  qt_Matrix;
    float qt_Opacity;
    float time;
    float viewW;
    float viewH;
    vec4  baseColor;
};

layout(binding = 1) uniform sampler2D art;

vec2 rotate2d(vec2 v, float a)
{
    float s = sin(a);
    float c = cos(a);
    return vec2(v.x * c - v.y * s, v.x * s + v.y * c);
}

// Same twist as the reference shader: rotation angle falls off as the square
// of the normalised distance from the centre.
vec2 twistPoint(vec2 p, vec2 center, float radius, float angle)
{
    vec2 d = p - center;
    float dist = length(d);
    if (dist < radius) {
        float ratio = (radius - dist) / radius;
        d = rotate2d(d, ratio * ratio * angle);
    }
    return center + d;
}

// Maps a point in screen space into a rotated square copy of the artwork.
// Returns false when the point lies outside the copy.
bool spriteUV(vec2 pos, vec2 center, float size, float angle, out vec2 uv)
{
    vec2 local = rotate2d(pos - center, -angle) / size + 0.5;
    uv = local;
    return local.x >= 0.0 && local.x <= 1.0
        && local.y >= 0.0 && local.y <= 1.0;
}

void main()
{
    vec2 p = vec2(qt_TexCoord0.x * viewW, qt_TexCoord0.y * viewH);

    // Reference speeds: +0.003, -0.008, -0.006 and +0.004 radians per
    // 33.3 ms frame, converted to radians per second.
    float a0 = time * 0.09;
    float a1 = -time * 0.24;
    float a2 = -time * 0.18;
    float a3 = time * 0.12;

    // Twisting samples the pre-twist composite.
    vec2 center = vec2(viewW, viewH) * 0.5;
    float radius = 0.9 * max(viewW, viewH);
    vec2 sp = twistPoint(p, center, radius, -3.25);

    // Sprite geometry from the reference implementation. Square sizes and
    // orbit radii are relative to the longer viewport edge so portrait windows
    // get the same full-screen composition as landscape ones.
    float ref = max(viewW, viewH);
    vec2 c0 = center;
    float s0 = ref * 1.25;

    vec2 c1 = vec2(viewW, viewH) * 0.4;
    float s1 = ref * 0.8;

    vec2 c2 = center
        + vec2(cos(a2 * 0.75), sin(a2 * 0.75)) * (ref * 0.25);
    float s2 = ref * 0.5;

    vec2 c3 = center + vec2(ref * 0.05)
        + vec2(cos(a3 * 0.75), sin(a3 * 0.75)) * (ref * 0.25);
    float s3 = ref * 0.25;

    // The largest copy is drawn first; the smallest sits on top.
    vec3 col = baseColor.rgb;
    vec2 uv;

    if (spriteUV(sp, c0, s0, a0, uv)) {
        vec4 s = texture(art, uv);
        col = col * (1.0 - s.a) + s.rgb;
    }
    if (spriteUV(sp, c1, s1, a1, uv)) {
        vec4 s = texture(art, uv);
        col = col * (1.0 - s.a) + s.rgb;
    }
    if (spriteUV(sp, c2, s2, a2, uv)) {
        vec4 s = texture(art, uv);
        col = col * (1.0 - s.a) + s.rgb;
    }
    if (spriteUV(sp, c3, s3, a3, uv)) {
        vec4 s = texture(art, uv);
        col = col * (1.0 - s.a) + s.rgb;
    }

    fragColor = vec4(col * qt_Opacity, qt_Opacity);
}
