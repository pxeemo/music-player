#version 440

// Standard Qt Quick ShaderEffect vertex shader for the full-screen gradient
// mesh. The uniform block has to match gradientmesh.frag byte-for-byte, even
// for the members this stage does not touch.

layout(location = 0) in vec4 qt_Vertex;
layout(location = 1) in vec2 qt_MultiTexCoord0;

layout(location = 0) out vec2 qt_TexCoord0;

layout(std140, binding = 0) uniform buf {
    mat4  qt_Matrix;
    float qt_Opacity;
    float time;
    float aspect;
    float seed;
    float weight1;
    float weight2;
    float weight3;
    float weight4;
    float weight5;
    vec4  color1;
    vec4  color2;
    vec4  color3;
    vec4  color4;
    vec4  color5;
};

void main()
{
    qt_TexCoord0 = qt_MultiTexCoord0;
    gl_Position = qt_Matrix * qt_Vertex;
}
