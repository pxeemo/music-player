#version 440

// Final backdrop pass. The mesh is warped in the vertex shader so the blurred
// square is gently pinched and stretched across the window, like the fixed
// warp in amlbg's tvOS style. The uniform block matches present.frag.

layout(location = 0) in vec4 qt_Vertex;
layout(location = 1) in vec2 qt_MultiTexCoord0;

layout(location = 0) out vec2 qt_TexCoord0;

layout(std140, binding = 0) uniform buf {
    mat4  qt_Matrix;
    float qt_Opacity;
    float viewW;
    float viewH;
    float crop;
    float saturation;
    float blackScrim;
    float whiteScrim;
    float grain;
    float frame;
};

// A fixed, organic lens warp. The initial overscan keeps every boundary
// outside the item even at the maximum displacement, so the mesh never leaves
// uncovered corners after warping.
vec2 organicWarp(vec2 uv)
{
    vec2 p = (uv - 0.5) * 1.32;

    p.x += 0.085 * sin(3.8 * uv.y + 0.3)
         + 0.035 * sin(8.6 * uv.y - 4.2 * uv.x);
    p.y += 0.075 * sin(3.4 * uv.x - 0.7)
         + 0.030 * cos(7.4 * uv.x + 4.0 * uv.y);

    return p + 0.5;
}

void main()
{
    vec2 warped = organicWarp(qt_MultiTexCoord0);
    qt_TexCoord0 = qt_MultiTexCoord0;
    gl_Position = qt_Matrix * vec4(warped * vec2(viewW, viewH), 0.0, 1.0);
}
