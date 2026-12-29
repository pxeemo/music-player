# Gradient mesh background

The now-playing screen can use a flowing gradient mesh behind the lyrics. It
is built in two stages: the track’s cover art is reduced to a five-colour
palette on the CPU, then `GradientMesh.qml` hands that palette to a
procedural fragment shader that paints the full-screen colour bands on the
GPU.

It can be selected as **Settings → Lyrics background → Gradient mesh**
(stored as `appearance/lyricsBackground=mesh`). `LyricsBackground.qml`
switches between `GradientMesh`, `BlurredArtwork` and a solid dark fallback.

## 1. Cover colour extraction

The palette lives on `Song` in `src/library/song.cpp` and is exposed to QML as
`Song.palette` and `Song.paletteWeights`. It is extracted lazily the first
time either property is read, cached for the lifetime of the `Song`, and
invalidated when `setArtworkSource()` changes the cover.

`extractPalette()` works on a small version of the cover:

1. `QImageReader` loads the artwork with auto-transform and requests a
   64×64 (aspect-preserving) decode, so colour extraction stays cheap.
2. Pixels with alpha below 128 are skipped.
3. Remaining pixels are grouped into a 16×16×16 histogram by the high four
   bits of each R, G and B channel. Each occupied bucket stores the average
   RGB of its pixels and its pixel count as a weight.
4. The buckets become weighted samples for **weighted k-means** with
   `PaletteSize = 5` clusters:
   - Initial centres use deterministic weighted k-means++ seeding. The first
     centre is the heaviest bucket; each following centre maximises
     `bucketWeight × squaredDistanceToNearestCentre`, so large colour areas
     are represented first while distant accents still get a slot.
   - Up to 12 iterations assign each sample to its nearest centre in RGB
     space and recompute each centre as the weighted mean of its cluster.
     Iteration stops early once no centre moves by more than 0.05 (on the
     0–255 channel scale); a final assignment pass settles the weights.
   - Empty clusters are discarded.
5. Clusters are sorted by weight, largest first. The palette is padded to
   exactly five entries with zero-weight slots (using the first cluster’s
   colour, or black) so the shader always has five colours and weights.
   The weights are the clusters’ share of the sampled cover pixels and sum
   to 1.

If there is no usable artwork, `Song::palette()` builds a deterministic
fallback palette from `qHash(title + artist)`: five HSV colours derived from
that hue (starting with `colorA()` and `colorB()`) with fixed weights
`0.30, 0.25, 0.20, 0.15, 0.10`.

This is why a mostly black cover produces a mostly black mesh with small
accent bands, while a bright cover keeps a bright base: the weights carry the
cover’s area proportions through to the shader.

## 2. Passing the palette to QML and the shader

`qml/nowplaying/GradientMesh.qml` is a full-screen `ShaderEffect`:

```qml
property color color1: coverPalette[0] ...   // five colours
property real weight1: coverWeights[0] ...   // five weights
property real time: 0
property real aspect: height > 0 ? width / height : 1.6
```

- `coverPalette` / `coverWeights` bind to `root.song.palette` and
  `root.song.paletteWeights`. The `color1..5` and `weight1..5` properties
  have static fallback colours/weights for when there is no song yet.
- `time` is advanced by a `FrameAnimation` running only while the background
  is visible, and `aspect` tracks the item’s width/height ratio.
- Each colour and weight has a 900 ms `Behavior` animation, so changing tracks
  cross-fades the mesh into the new palette while the motion continues.
- In Qt Quick, `ShaderEffect` properties are automatically exposed as
  uniforms to the shader when their names match. Here they map to the fields
  of the shared `std140` uniform block: `time`, `aspect`, `weight1..5` and
  `color1..5` (`QColor` becomes a `vec4`). Qt’s standard `qt_Matrix` and
  `qt_Opacity` are included alongside them.

The shader pair is compiled to `.qsb` files at build time by `qt_add_shaders`
in `CMakeLists.txt` and loaded as
`qrc:/shaders/gradientmesh.frag.qsb` and `...vert.qsb`.

`gradientmesh.vert` just passes the texture coordinate through and applies
`qt_Matrix`. It declares the same uniform block as the fragment shader, even
though it only uses `qt_Matrix`, because both stages must describe the same
buffer layout.

## 3. Painting the mesh in the fragment shader

`qml/nowplaying/shaders/gradientmesh.frag` is completely procedural: it
samples no textures and only changes per frame through `time`.

1. **Coordinate setup and drift.** Starting from `qt_TexCoord0`, it moves the
   origin to the screen centre and corrects for aspect ratio. A smooth value
   noise (`noise()` built on `hash22()`) sampled at
   `vec2(time * 0.035, uv.x * uv.y)` produces an angle that rotates the whole
   colour field slowly. The coordinates are un-stretched around that
   rotation so the bands rotate without distorting.
2. **Fluid warping.** Two sine ripples at different frequencies and a small
   value-noise offset displace the rotated coordinates, making the band
   boundaries wander like a fluid. The ripple time is `time * 0.32`.
3. **Weighted colour bands.** The five weights are clamped to non-negative
   values. Because the palette is ordered from most to least dominant, each
   successive colour claims a share of what remains:

   ```glsl
   share2 = w2 / (w1 + w2)
   share3 = w3 / (w1 + w2 + w3)
   share4 = w4 / (w1 + w2 + w3 + w4)
   share5 = w5 / total
   ```

   `bandCoord()` projects the warped point onto a rotated direction for each
   band (mostly horizontal with a few slanted axes), normalises it to `[0,1]`
   over the rotated screen extent, and returns a coordinate `s`. The
   `boundary()` helper turns `s` into a soft `smoothstep` mask at
   `1 - share`; its half-width is normally wide and soft, and a slow
   `crispness()` focus wave tightens it briefly at rare peaks. Zero-weight
   slots are disabled with a `step(1e-4, wN)` check, so missing colours never
   appear.
4. **Compositing and finishing.** The shader starts with `color1` and
   successively `mix`es in colours 2–5 using those masks. It then lifts
   saturation slightly (`1.08`), applies a radial vignette that darkens the
   screen edges for lyric readability, scales brightness to `0.94`, and adds
   a small sub-LSB dither to prevent banding in the smooth gradients. The
   result is output premultiplied as `vec4(col * qt_Opacity, qt_Opacity)`.

## Relevant files

| File | Role |
| --- | --- |
| `src/library/song.cpp` | `extractPalette()`: cover downscale, histogram, weighted k-means, fallback palette |
| `src/library/song.h` | `palette` / `paletteWeights` properties and cache invalidation |
| `qml/nowplaying/GradientMesh.qml` | `ShaderEffect` bridge, per-frame time, aspect and palette cross-fade |
| `qml/nowplaying/shaders/gradientmesh.vert` | Full-screen vertex shader and matching uniform block |
| `qml/nowplaying/shaders/gradientmesh.frag` | Procedural rotating, warped, weighted colour bands |
| `qml/nowplaying/LyricsBackground.qml` | Selects the mesh background from Settings |
| `CMakeLists.txt` | Compiles the shader pair with `qt_add_shaders` |
