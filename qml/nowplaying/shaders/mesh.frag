#version 440

// Apple Music-style gradient mesh: five colour fields, weighted by how much of
// the cover each colour covers, drift across the canvas. A gentle domain warp
// bends the blobs into an organic mesh, and a moving focus field sharpens some
// regions into flatter plateaus with crisp rims before letting them soften
// again.
//
// Everything is procedural and evaluated per fragment, so no textures are
// sampled and the only per-frame update is the `time` uniform.

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4  qt_Matrix;
    float qt_Opacity;
    float time;
    float aspect;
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

float blob(vec2 p, vec2 center, float radius, float sharpness)
{
    vec2 d = p - center;
    float q = dot(d, d) / (radius * radius);
    // Super-Gaussian falloff. sharpness = 1 is the soft round blob; larger
    // values flatten the middle and steepen the rim, giving a more defined
    // colour edge. Clamping q avoids pow(0, ...) edge cases.
    return exp(-2.4 * pow(max(q, 1e-6), sharpness));
}

void main()
{
    vec2 uv = qt_TexCoord0;
    // Centred, aspect-corrected coordinates: x spans [-aspect/2, aspect/2],
    // y spans [-0.5, 0.5], so the blobs stay round at any window shape.
    vec2 p = (uv - 0.5) * vec2(aspect, 1.0);

    // Gentle drift: clearly moving within a few seconds, a full cycle in
    // around 22 s.
    float t = time * 0.38;

    // Two layers of low-frequency warping keep the colour boundaries moving
    // like a fluid mesh rather than sliding rigid shapes.
    vec2 warp = vec2(
        sin(p.y * 1.9 + t * 1.10) + 0.55 * sin(p.x * 2.4 - t * 0.70 + 0.6),
        cos(p.x * 2.1 - t * 0.90) + 0.55 * cos(p.y * 2.7 + t * 0.50 + 1.1)
    );
    vec2 q = p + warp * 0.20;
    q += 0.065 * vec2(sin(q.y * 3.2 + t * 1.30), cos(q.x * 3.0 - t * 1.15));

    float ax = aspect;
    vec3 acc = vec3(0.0);
    float total = 0.0;
    float w;

    // A slowly drifting field picks out patches where the blobs sharpen into
    // flatter plateaus with a crisp rim. Most of the canvas stays soft, and
    // each patch tightens and relaxes as the field sweeps past.
    float focus = sin(q.x * 1.45 + q.y * 0.95 - t * 0.85 + 0.4);
    float sharpness = 1.02 + 1.05 * smoothstep(0.45, 0.9, focus);

    // Area weights become blob sizes rather than flat multipliers: a colour
    // that covers 60% of the cover gets a large field, while a 5% accent
    // still reaches full strength in a small pocket. The sqrt makes the blob
    // area track the original proportion.
    float s1 = clamp(sqrt(5.0 * max(weight1, 0.0)), 0.22, 2.0);
    float s2 = clamp(sqrt(5.0 * max(weight2, 0.0)), 0.22, 2.0);
    float s3 = clamp(sqrt(5.0 * max(weight3, 0.0)), 0.22, 2.0);
    float s4 = clamp(sqrt(5.0 * max(weight4, 0.0)), 0.22, 2.0);
    float s5 = clamp(sqrt(5.0 * max(weight5, 0.0)), 0.22, 2.0);
    float a1 = step(1e-4, weight1);
    float a2 = step(1e-4, weight2);
    float a3 = step(1e-4, weight3);
    float a4 = step(1e-4, weight4);
    float a5 = step(1e-4, weight5);

    // A small dark base keeps gaps between blobs deep instead of pure black.
    const vec3 base = vec3(0.024, 0.024, 0.035);
    acc += base * 0.04;
    total += 0.04;

    w = blob(q, vec2(ax * (-0.29 + 0.14 * sin(t * 0.72)),
                     -0.26 + 0.16 * cos(t * 0.61)), 0.68 * s1, sharpness) * a1;
    acc += color1.rgb * w;
    total += w;

    w = blob(q, vec2(ax * (0.30 + 0.14 * cos(t * 0.63)),
                    0.25 + 0.15 * sin(t * 0.81 + 0.7)), 0.72 * s2, sharpness) * a2;
    acc += color2.rgb * w;
    total += w;

    w = blob(q, vec2(ax * (-0.04 + 0.24 * sin(t * 0.52 + 1.3)),
                    0.33 + 0.14 * cos(t * 0.74 + 0.5)), 0.54 * s3, sharpness) * a3;
    acc += color3.rgb * w;
    total += w;

    w = blob(q, vec2(ax * (0.38 + 0.15 * sin(t * 0.68 + 2.1)),
                    -0.32 + 0.16 * cos(t * 0.57 + 1.1)), 0.50 * s4, sharpness) * a4;
    acc += color4.rgb * w;
    total += w;

    w = blob(q, vec2(ax * (-0.37 + 0.16 * cos(t * 0.61 + 0.9)),
                    0.04 + 0.22 * sin(t * 0.66 + 2.0)), 0.55 * s5, sharpness) * a5;
    acc += color5.rgb * w;
    total += w;

    vec3 rgb = acc / total;

    // Preserve the cover's brightness: light covers stay light instead of
    // being pulled towards black, while dark ones remain dark on their own.
    float luma = dot(rgb, vec3(0.2126, 0.7152, 0.0722));
    rgb = mix(vec3(luma), rgb, 1.15);

    // Only a gentle edge falloff keeps controls and lyrics readable without
    // painting large black corners over a bright palette.
    float vignette = 1.0 - smoothstep(0.30, 0.96, length((uv - 0.5) * vec2(0.95, 1.05)));
    rgb *= mix(0.62, 1.0, vignette);
    rgb *= 0.94;

    // A fraction of a code value of noise breaks up banding in the soft
    // gradients without being visible as grain.
    float noise = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453);
    rgb += (noise - 0.5) / 255.0;

    fragColor = vec4(rgb * qt_Opacity, qt_Opacity);
}
