#version 440

// Cover-derived flowing colour field, inspired by a Shadertoy-style noise
// rotated gradient. Palette colours are laid out in bands whose area follows
// each colour's share of the cover, then rotated, warped and rippled so the
// bands drift across the screen. Boundaries stay soft washes almost all the
// time, briefly tightening into a more defined edge only at rare focus peaks.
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

vec2 hash22(vec2 p)
{
    p = vec2(dot(p, vec2(2127.1, 81.17)), dot(p, vec2(1269.5, 283.37)));
    return fract(sin(p) * 43758.5453);
}

// Smooth value noise in [0, 1].
float noise(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    float n = mix(
        mix(dot(-1.0 + 2.0 * hash22(i + vec2(0.0, 0.0)), f - vec2(0.0, 0.0)),
            dot(-1.0 + 2.0 * hash22(i + vec2(1.0, 0.0)), f - vec2(1.0, 0.0)), u.x),
        mix(dot(-1.0 + 2.0 * hash22(i + vec2(0.0, 1.0)), f - vec2(0.0, 1.0)),
            dot(-1.0 + 2.0 * hash22(i + vec2(1.0, 1.0)), f - vec2(1.0, 1.0)), u.x),
        u.y);
    return 0.5 + 0.5 * n;
}

mat2 rotate2d(float angle)
{
    float s = sin(angle);
    float c = cos(angle);
    return mat2(c, -s, s, c);
}

// Project the warped point onto an axis and normalise it to [0, 1] over the
// screen's rotated bounding extent, so every colour band stays on screen at
// every rotation angle.
float bandCoord(vec2 p, vec2 dir, float angle, float ratio)
{
    float c = cos(angle);
    float s = sin(angle);
    vec2 a = vec2(dir.x * c - dir.y * ratio * s, dir.x * s + dir.y * ratio * c);
    float radius = 0.5 * abs(a.x) + 0.5 / ratio * abs(a.y);
    return clamp(0.5 + dot(p, dir) / (2.0 * max(radius, 1e-4)), 0.0, 1.0);
}

// Crispness in [0, 1]: almost always zero, so boundaries stay soft washes.
// Only around the peak of a slow, barely wandering focus wave does a patch
// briefly tighten into a defined edge.
float crispness(vec2 p, float t, float phase)
{
    float focus = sin(t * 0.27 + phase + dot(p, vec2(0.45, 0.35)));
    return smoothstep(0.98, 1.0, focus);
}

// Mix mask for one palette band. `share` is the fraction of the remaining
// colour area this band claims, so using a boundary at 1 - share and a half
// width no larger than share keeps the cover's colour proportions intact.
float boundary(float s, float share, float enabled, float crisp)
{
    if (enabled < 0.5)
        return 0.0;
    if (share >= 0.999)
        return 1.0;
    float threshold = 1.0 - share;
    float halfWidth = min(mix(0.03, share, 1.0 - crisp), share);
    return smoothstep(threshold - halfWidth, threshold + halfWidth, s);
}

void main()
{
    vec2 uv = qt_TexCoord0;
    float ratio = max(aspect, 1e-3);

    // Start centred, then rotate the field with a noise-driven angle while
    // keeping the aspect correction.
    vec2 tuv = uv - 0.5;
    float degree = noise(vec2(time * 0.035, tuv.x * tuv.y));
    float angle = radians((degree - 0.25) * 720.0 + 180.0);
    tuv.y *= 1.0 / ratio;
    tuv *= rotate2d(angle);
    tuv.y *= ratio;

    // Ripples and a little noise keep the bands moving like a fluid field.
    float t = time * 0.32;
    float frequency = 8.0;
    float amplitude = 100.0;
    tuv.x += sin(tuv.y * frequency + t) / amplitude;
    tuv.y += sin(tuv.x * frequency * 1.5 + t) / (amplitude * 0.5);
    tuv += (noise(tuv * 10.0 + t) - 0.5) * 0.1;

    // Palette colours are ordered from most to least prominent. Each new
    // colour claims its share of what is left, so a mostly black cover stays
    // mostly black while a bright cover keeps its light base.
    float w1 = max(weight1, 0.0);
    float w2 = max(weight2, 0.0);
    float w3 = max(weight3, 0.0);
    float w4 = max(weight4, 0.0);
    float w5 = max(weight5, 0.0);
    float total = max(w1 + w2 + w3 + w4 + w5, 1e-5);

    float share2 = w2 / max(w1 + w2, 1e-5);
    float share3 = w3 / max(w1 + w2 + w3, 1e-5);
    float share4 = w4 / max(w1 + w2 + w3 + w4, 1e-5);
    float share5 = w5 / total;

    float active2 = step(1e-4, w2);
    float active3 = step(1e-4, w3);
    float active4 = step(1e-4, w4);
    float active5 = step(1e-4, w5);

    float s2 = bandCoord(tuv, vec2(1.0, 0.0), angle, ratio);
    float s3 = bandCoord(tuv, vec2(0.25, 1.0), angle, ratio);
    float s4 = bandCoord(tuv, vec2(1.0, -0.8), angle, ratio);
    float s5 = bandCoord(tuv, vec2(-0.65, 1.0), angle, ratio);

    vec3 col = color1.rgb;
    col = mix(col, color2.rgb,
              boundary(s2, share2, active2, crispness(tuv, t, 0.0)));
    col = mix(col, color3.rgb,
              boundary(s3, share3, active3, crispness(tuv, t, 0.12)));
    col = mix(col, color4.rgb,
              boundary(s4, share4, active4, crispness(tuv, t, 0.24)));
    col = mix(col, color5.rgb,
              boundary(s5, share5, active5, crispness(tuv, t, 0.36)));

    // Pure palette fields do not wash out towards grey as much as summed
    // blobs did, so only a small saturation lift is needed.
    float luma = dot(col, vec3(0.2126, 0.7152, 0.0722));
    col = mix(vec3(luma), col, 1.08);

    // Keep the overall brightness close to the cover while gently dimming the
    // edges so controls and lyrics stay readable.
    float vignette = 1.0 - smoothstep(0.30, 0.96, length((uv - 0.5) * vec2(0.95, 1.05)));
    col *= mix(0.62, 1.0, vignette);
    col *= 0.94;

    // A fraction of a code value of noise breaks up banding in the soft
    // transitions without being visible as grain.
    float dither = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453);
    col += (dither - 0.5) / 255.0;

    fragColor = vec4(col * qt_Opacity, qt_Opacity);
}
