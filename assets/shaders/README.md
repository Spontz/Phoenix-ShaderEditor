# Shader catalog (`assets/shaders/`)

The editor renders in **two passes**: a model shader (`model_*.glsl`) draws the
geometry into color and depth textures, and a post-processing shader
(`post/post_*.glsl`) filters that whole image. Every shader is commented in
English and its editable uniforms have default values. The uniform reference is
in [docs/shader-uniforms.md](../../docs/shader-uniforms.md).

## Model shaders (first pass)

| File | Purpose |
|---|---|
| `model_mega_material.glsl` | **Recommended.** Metallic-roughness PBR with procedural environment lighting (reflections on metals and paint), ACES tone mapping and Fresnel glass, or classic Blinn-Phong, depending on the material. |
| `model_toon_material.glsl` | Cel shading with flat bands, a hard highlight and an ink outline. |
| `model_rim_lighting_material.glsl` | Soft light and a Fresnel halo on silhouettes. |
| `model_hatching_material.glsl` | Pencil drawing with irregular strokes, paper grain and contours. |
| `model_noise_distortion_material.glsl` | Animated fractal-noise distortion and erosion (press Play). |
| `model_basic.glsl` | Flat color; minimal template. |
| `model_textured.glsl` | Unlit diffuse texture; shows a checkerboard without one. |
| `model_uniforms.glsl` | Example of editable uniforms. |
| `model_pixel_lighting.glsl` | Readable per-pixel Blinn-Phong. |
| `model_diagnostics.glsl` | Solid white to check geometry. |

All of them apply skinning, so they work with animated models.

### Model debug shaders

| File | What it checks |
|---|---|
| `model_debug_normals.glsl` | `mode`: 0 normals, 1 with normal map, 2 tangents, 3 bitangents, 4 front/back faces. |
| `model_debug_uv.glsl` | UV checkerboard and per-tile grid. |
| `model_debug_skinning.glsl` | One color per bone; `selectedBone` shows one bone's weight map. |
| `model_debug_textures.glsl` | `channel` 0–6: diffuse, normal, metallic, roughness, emissive, specular, height (magenta = no texture). |
| `model_debug_playback.glsl` | `t`, `tend`, `beat` and viewport size as a HUD. |

### Legacy

`legacy/model_*.glsl` are single-feature examples (skinning, bump mapping,
untextured materials, PBR and its artistic variant) that predate
`model_mega_material.glsl`. Unlike the current templates,
`model_bump_mapping` and `model_material_pixel_lighting` do not apply skinning.

## Post-processing shaders (second pass)

Open the file in the **Post-processing** tab and press **Update Shader**;
`post_passthrough.glsl` restores the original image.

| File | Effect | Uses depth |
|---|---|---|
| `post_ssao.glsl` | Screen space ambient occlusion for any scene, animation or material (`aoOnly` shows the occlusion). | ✔ |
| `post_depth_of_field.glsl` | Bokeh blur; autofocus at the center or `focusDistance`. | ✔ |
| `post_fog.glsl` | Distance and height fog, sun glow and drifting mist. | ✔ |
| `post_comic.glsl` | Ink on silhouettes and creases, posterized colors and halftone dots. | ✔ |
| `post_depth_contours.glsl` | Sonar: lines of equal distance and a pulse sweeping the scene (press Play). | ✔ |
| `post_hologram.glsl` | Hologram with glowing rim, scanlines and grid. | ✔ |
| `post_thermal.glsl` | Thermal camera; closer surfaces are hotter. | ✔ |
| `post_bloom.glsl` | Wide, cheap glow using mipmaps. | |
| `post_cinematic.glsl` | Chromatic aberration, grading, vignette, grain and 2.39:1 bars. | |
| `post_crt.glsl` | Old CRT television. | |
| `post_glitch.glsl` | Animated digital glitches. | |
| `post_night_vision.glsl` | Night vision goggles. | |
| `post_oil_paint.glsl` | Oil painting (Kuwahara filter). | |
| `post_pixel_art.glsl` | Pixel art with Bayer dithering. | |
| `post_ascii.glsl` | ASCII art. | |
| `post_edges.glsl` | Sobel edges. | |
| `post_color_grade.glsl` | Saturation, contrast and tint. | |
| `post_passthrough.glsl` | No effect. | |

### Post-processing debug shaders

| File | What it checks |
|---|---|
| `post_debug_depth.glsl` | `mode`: 0 false color, 1 linear grayscale, 2 raw depth, 3 world-space grid. Legend at the bottom. |
| `post_debug_normals.glsl` | Normals rebuilt from depth (`worldSpace`). |
| `post_debug_buffers.glsl` | Four quadrants: color, linear depth, mip pyramid (`mipLevel`) and a built-in test pattern. |

## Suggested combinations

- **Cobra** (`assets/models/CobraRoadster`): `model_mega_material` with
  `post_depth_of_field` or `post_ssao`.
- **City** (`assets/models/CyberpunkCity`): `model_mega_material` with
  `post_bloom` or `post_fog`.
- **Hatching** on Fox: `model_hatching_material`; a `(1.0, 0.88, 0.74)` background
  looks like warm paper.
- **Noise distortion** on Fox: lower `noiseScale` (for example 0.03) and raise
  `distortionAmplitude`.

## Notes

- Transparent materials (glass) do not write depth, so depth effects see through
  them.
- Baked ambient occlusion textures are not used by `model_mega_material` yet.
