# Specification: Two-pass shader preview

**Status:** Closed — implemented, with manual desktop verification outstanding  
**Closed:** 2026-12-29

The post-processing inputs and examples were later extended by
[012 depth effects and showcase](../012-depth-effects-showcase/spec.md).

## Goal

Render the selected primitive or imported model with its material shader, then
process the entire resulting Render image with a separate post-processing
shader. The application UI is not post-processed.

## Requirements

- Material and post-processing shaders have independent documents, file paths,
  dirty state, edit history, compilation results and user uniform values. The
  editor exposes them as Material and Post-processing tabs. Open, Save, Save
  As, Update and keyboard shortcuts operate on the selected tab.
- Both shader types use the existing Phoenix `.glsl` format with exactly one
  `#type vertex` and one `#type fragment` section. Existing material shaders
  and workflows remain compatible.
- The post-processing vertex input is a full-screen triangle with
  `layout(location = 0) in vec2 aPos`, in clip-space coordinates; example
  vertex shaders derive UV coordinates from `aPos`. No 3D mesh, bones or
  material attributes are supplied in this pass.
- Load an editable pass-through post-processing shader at startup. It samples
  the scene color without altering it. A failed compilation must report the
  affected stage and preserve the last valid program and independent state.
- Render the scene, including its background and transparency, to an offscreen
  color texture and a sampleable depth texture. Run the post-processing program
  over a full-screen primitive into a separate output texture; never sample a
  texture attached to the active draw framebuffer.
- Post-processing built-ins, reserved only for this shader type:
  - `sampler2D iChannel0`: scene color, RGBA, including background.
  - `sampler2D iChannel1`: scene depth, OpenGL window depth in [0, 1], where
    1 is the cleared background; perspective depth is non-linear. Transparent
    meshes follow the existing depth-write behavior.
  - `vec3 iResolution`: actual framebuffer pixel width, height and pixel aspect
    ratio 1.0.
  - `float iTime`: the existing playback clock in seconds, including its
    Play/Pause/Reset and section-duration behavior.
- The uniforms above are engine supplied and not user-editable. Other
  supported uniforms are editable independently from the material. Incorrect
  types for reserved names produce an explicit error rather than silently
  binding incompatible data.
- Built-in sampler slots cannot collide with user image samplers. Resizing,
  depth attachment allocation, GPU resource lifetime and framebuffer errors
  must be handled explicitly.
- Scene and output textures use matching framebuffer dimensions; texture
  coordinates use OpenGL's bottom-left origin. Identity output preserves the
  scene color and alpha without an additional color-space conversion.
- The default shader and examples are runtime assets copied beside the
  application. Failure to load the default must be reported explicitly.
- Supply pass-through, color grading, edge detection and ASCII examples in
  assets. Post-processing applies to the whole preview, not ImGui itself.
- Explain the two shader types, their uniforms, image origin, texture sampling,
  depth limitations, playback and workflows in documentation.

## Verification

Tests must exercise identity output, color filtering, sampleable depth and
resolution at multiple sizes, playback time, independent documents/uniforms,
error recovery, asset parsing, and unchanged material rendering and model
animation. Run Debug and Release tests including an OpenGL context on Windows.
Manual verification of tab focus, file actions and visual examples must be
reported separately from automated tests.

Windows Debug and Release builds and CTest pass with
`SHADEREDITOR_TEST_OPENGL=1`. Tests cover identity pixels, filters, depth,
resolution after resize, playback, image sampler isolation, error recovery,
independent document history, and an animated model. Interactive desktop
verification and builds on other platforms have not been performed.

## Reference

Names and types `iResolution`, `iTime` and `iChannel0` follow
[Shadertoy's documented inputs](https://www.shadertoy.com/howto). This is a
documented subset, not full Shadertoy source or `mainImage` compatibility.
`iChannel1` is assigned to scene depth by this application.
