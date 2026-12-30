#version 440

// Output pass: crop and sample the warped blurred field, then apply the tvOS
// colour grade: a second saturation lift, black/white scrims, range clamping
// and a fine moving grain. The uniform block matches present.vert.

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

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

layout(binding = 1) uniform sampler2D source;

vec3 saturateBy(vec3 c, float amount)
{
    return mix(vec3(dot(c, vec3(0.3, 0.59, 0.11))), c, amount);
}

float hash(vec3 p)
{
    p = fract(p * 0.1031);
    p += dot(p, p.zyx + 31.32);
    return fract((p.x + p.y) * p.z);
}

float noise(vec3 p)
{
    return (hash(p) * 8.0 + hash(p + 17.3) * 4.0
        + hash(p + 41.7) * 2.0 + hash(p + 73.1)) / 15.0;
}

void main()
{
    vec2 uv = (qt_TexCoord0 - 0.5) * crop + 0.5;
    vec3 c = texture(source, uv).rgb;
    c = min(saturateBy(c, saturation), vec3(0.995));
    c = mix(c, vec3(0.0), blackScrim);
    c = mix(c, vec3(1.0), whiteScrim);
    c = clamp(c, vec3(0.07), vec3(0.97));
    c = mix(c, vec3(1.0), noise(vec3(gl_FragCoord.xy, frame)) * grain);

    fragColor = vec4(clamp(c, 0.0, 1.0) * qt_Opacity, qt_Opacity);
}
