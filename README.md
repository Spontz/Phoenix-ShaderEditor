<p align="center">
  <img src="docs/screenshots/header.png" alt="Spontz Phoenix Shader Editor" width="360">
</p>

# Phoenix Shader Editor

Phoenix Shader Editor is a desktop OpenGL 4.6 shader workspace for editing Phoenix-style
single-file GLSL shaders, previewing them on built-in 3D primitives, and arranging the
tool panels in a dockable Dear ImGui layout.

## Features

- Load, edit, and save Phoenix `.glsl` files containing `#type vertex` and `#type fragment`
- `Save shader` and `Update Shader` actions for the active shader document
- `Save As...` support for writing the current shader pair to a new path
- Live preview on plane, cube, torus, sphere, and cylinder
- Assimp model import from the File menu or the Render panel (`.glb`, `.gltf`, `.fbx`,
  `.obj`, and `.dae`)
- Imported model materials and textures, including textures embedded in `.glb` files
- Skeletal animation playback with an animation selector in the Render panel
- Model-size-aware orbit, pan, zoom, framing, and clipping
- Dockable editor, render, uniforms, diagnostics, configuration, and shader error panels
- Configurable shader-editor text size and VSync in the `Config` panel
- Render-panel FPS readout and configurable preview background color
- `Ctrl+Enter` and button-driven shader recompilation
- Shader editor undo/redo (`Ctrl+Z`, `Ctrl+Y` or `Ctrl+Shift+Z`), literal
  search (`Ctrl+F`), and search/replace (`Ctrl+H`)
- Automatic highlighting of all occurrences of selected text
- Independent material and post-processing shader tabs, with a second
  full-screen pass over the Render preview, including its background
- Editable runtime uniforms including `float`, `int`, `bool`, `vec2`, `vec3`,
  `vec4`, `mat2`, `mat3`, `mat4`, and `sampler2D`
- Mouse-driven preview navigation
  - Left drag: orbit the free camera around the scene
  - Right drag: pan the free camera
  - `Reset View`: restore the default framing
- GLM-based math pipeline for preview transforms and uniform upload
- Phoenix-compatible engine-provided shader uniforms and vertex attributes
- Bundled shader catalog covering plain examples, a single "mega" material
  shader for any Assimp import (bones + PBR/Blinn-Phong + every material map),
  stylized variants (toon/cel shading, rim lighting), and the legacy
  per-feature shaders kept as reference (see "Bundled shaders" below and
  [assets/shaders/README.md](assets/shaders/README.md))
- Built-in primitives (plane/cube/torus/sphere/cylinder) and imported Assimp
  models share the same 7-attribute vertex layout, so any bundled shader can
  render either a primitive or a loaded model interchangeably

### Opening files

The shader and model open dialogs each remember their own last selected folder
during the application session. Opening one does not change the other's folder;
cancelling keeps the previous folder. Initially, both use the executable folder.

### Finding and replacing text

Use **Search** or `Ctrl+F` in the Shader Editor to find literal,
case-sensitive text. **Next** and **Previous** wrap around the document;
`Enter`/`Shift+Enter` in the Find field and `F3`/`Shift+F3` also navigate.
**Search and Replace** or `Ctrl+H` adds **Replace one** and **Replace all**.
An empty replacement removes the matches, and one undo reverses Replace all.
Selecting text highlights its other identical occurrences without modifying it.
Search fields are single-line, while selected text can span lines. Use `Ctrl+Z`
to undo and `Ctrl+Y` or `Ctrl+Shift+Z` to redo edits, replacements and formatting
when the editor has focus. Opening another document clears its undo history.
See the [archived specification](specs/archive/010-editor-search-replace/spec.md)
for requirements and verification limitations.

### Material and post-processing shaders

The **Material** tab edits the shader used to draw the primitive or imported
model. The **Post-processing** tab edits a separate shader applied to the
complete Render image after the scene has been drawn. The editor UI itself is
never filtered. Each tab retains its own document, file path, undo history and
uniform values. Open, Save, Save As, Update, `Ctrl+S`, and `Ctrl+Enter` apply
to the active tab; the Uniforms panel also follows the active tab.

1. **Scene pass:** the `model_*.glsl` shader runs on the model or primitive
   vertices and fragments; the renderer writes scene color and depth textures.
2. **Screen pass:** the `post_*.glsl` shader runs on a full-screen triangle,
   sampling the scene textures and producing a separate output texture. The
   Render panel displays that output; ImGui is drawn afterwards.

The two passes address different inputs: a model shader can skin vertices,
use material textures and light a mesh, whereas a post shader can inspect
neighboring pixels or transform the complete image, including its background.
For example, Sobel edges and ASCII use the second pass. Files keep their
existing folders: models in `assets/shaders/` or `assets/shaders/legacy/`,
post-processing shaders in `assets/shaders/post/`. Old filenames gained the
corresponding `model_` or `post_` prefix; archived specifications retain
historical names. Existing external `.glsl` files do not need to be renamed.

At startup the post-processing tab loads `assets/shaders/post/post_passthrough.glsl`.
Open another `.glsl` file in that tab and press **Update Shader** to apply it.
If compilation fails, the error is shown and the last valid effect remains
active. Examples in `assets/shaders/post/` include pass-through, color grading,
Sobel color edges, ASCII and animated depth contours. To restore the original appearance, open the
pass-through shader again.

Both shader types use the Phoenix `#type vertex` / `#type fragment` format.
The post-processing vertex shader receives a full-screen triangle through
`layout(location = 0) in vec2 aPos` in clip space. UVs derived as
`aPos * 0.5 + 0.5` use OpenGL's bottom-left origin. These post-processing
uniforms are supplied automatically and are not editable:

| Uniform | Type | Value |
|---|---|---|
| `iChannel0` | `sampler2D` | Rendered scene color and alpha, including background |
| `iChannel1` | `sampler2D` | Scene window depth, 0–1; cleared background is 1 |
| `iResolution` | `vec3` | Framebuffer width, height in pixels and pixel aspect ratio 1 |
| `iTime` | `float` | The existing playback time in seconds, controlled by Play/Pause/Reset |

Depth is non-linear for perspective cameras, not distance in world units.
Transparent surfaces follow the existing depth-write behavior; they may not
appear in the depth texture. Color and depth have matching dimensions, and the
pass-through shader introduces no additional color-space conversion.
Other supported uniforms and image samplers are editable independently from
the material shader. The names above are a subset inspired by
[Shadertoy](https://www.shadertoy.com/howto); `iChannel1` specifically means
scene depth here. Shadertoy `mainImage`, multipass buffers and its other inputs
are not automatically supported.

### Material shader engine-provided uniforms

The preview engine supplies these Phoenix-compatible values automatically on
every rendered frame or imported-mesh draw where applicable. Camera matrices
and `uCameraPos` are hidden; other auto values may appear as read-only in the
`Uniforms` panel. Imported mesh material values apply per mesh; primitives
do not have imported material data. Declaring and using an appropriate uniform
is enough to receive it:

- `uniform mat4 view`: view matrix of the active camera (free camera or the
  selected model camera), exactly as Phoenix supplies it.
- `uniform mat4 projection`: projection matrix of the active camera.
- `uniform mat4 MVP`: model-view-projection matrix for the preview. It is always
  computed as `projection * view * model`, so the three matrices can never
  disagree.
- `uniform mat4 model`: model matrix of the mesh being drawn, as authored in the
  model file, times its animated scene-node transform for node-keyframed
  objects. Orbit and pan move the free camera rather than the model, so this
  never contains preview navigation. Useful for transforming normals and
  tangents into world space.
- `uniform vec3 uCameraPos`: world-space position of the **active** camera. When
  a model camera is selected it follows that camera, including its keyframe
  animation, and is re-evaluated every frame.
- `uniform float t`: elapsed playback time in seconds.
- `uniform float tend`: configured playback section duration in seconds; it
  is always greater than `1.0` and reaching it resets `t` to `0.0`.
- `uniform float beat`: normalized current beat phase in `[0, 1)`, derived from
  elapsed time and BPM; it resets to `0` at each beat boundary.
- `uniform float vpWidth`: current Render preview viewport width in pixels.
- `uniform float vpHeight`: current Render preview viewport height in pixels.
- `uniform float aspectRatio`: current Render preview viewport width divided by
  height.
- `uniform vec3 Mat_Ka`, `Mat_Kd`, `Mat_Ks`: active mesh ambient, diffuse, and
  specular material colors.
- `uniform float Mat_KsStrenght`: active mesh specular strength.
- `uniform mat4 gBones[100]`: active skeletal animation bone transforms.
- `texture_*` sampler uniforms such as `texture_diffuse1`,
  `texture_specular1`, `texture_normal1`, `texture_emissive1`,
  `texture_metalness1`, `texture_roughness1`, and `texture_height1`: active
  mesh texture slots, loaded from external files or embedded model images.
  Samplers can also appear in the Uniforms panel for manual image selection on
  primitives; imported material textures take precedence on model draws.
- `uniform float metallicFactor`, `roughnessFactor`, `transmissionFactor`,
  `materialOpacity`: active mesh glTF metallic-roughness/transmission factors.
- `uniform bool hasPbrTextures`, `hasDiffuseTexture`, `hasNormalMap`,
  `hasEmissiveTexture`, `hasSpecularMap`, `hasHeightMap`, `hasPbrWorkflow`:
  whether the active mesh has a dedicated texture/workflow for that channel,
  so a shader can fall back to the scalar factors/colors above when it does
  not. All of these flags are engine-supplied and read-only in the `Uniforms`
  panel, like the factors they gate.
- `uniform vec3 emissiveFactor`: active mesh glTF emissive color.

The bundled `assets/models/NormalTangentTest/NormalTangentTest.glb` is a
royalty-free Khronos CC0 sample with embedded normal maps; use it with
`model_mega_material.glsl` (or `legacy/model_bump_mapping.glsl`) to validate tangent-space
bump mapping. See "Bundled shaders" below for a description of every shader
shipped with the project.

Imported model vertex attributes **and** built-in primitives now share one
vertex layout: `aPos` (0), `aNormal` (1), `aTexCoords` (2), `aTangent` (3),
`aBiTangent` (4), `aBoneID` (5), and `aBoneWeight` (6). Primitives compute flat
per-face normals/tangents at generation time and upload zeroed bone
ids/weights (resolving to an identity skin transform), so **any** bundled
shader — whether written for a primitive or for an imported model — renders
correctly against either kind of render target.

Declare and use these names in shader stages that need them. Other uniforms
declared by the shader are discovered after a successful compile and remain
editable from the `Uniforms` panel. For the full per-shader inventory of
uniform names, types and purposes, including post-processing examples and
legacy shaders, see [shader-uniforms.md](docs/shader-uniforms.md).

### Bundled shaders

All bundled shaders live in `assets/shaders/`. Each is a single `.glsl` file
with a `#type vertex` and `#type fragment` section. See
[assets/shaders/README.md](assets/shaders/README.md) for the full catalog and
[specs/archive/008-mega-shader-pbr-lighting/contracts/shader-catalog.md](specs/archive/008-mega-shader-pbr-lighting/contracts/shader-catalog.md)
for the original design contract. Since the primitive and imported-model
vertex layouts are unified (see above), the model shaders below can be applied
to a built-in primitive or an imported model. Post-processing shaders instead
consume the full scene image.

**Category 1 — learning / template** (no Assimp material data or bones):

- `model_basic.glsl` — flat-shaded solid color from a single `uniform vec3 color`;
  the minimal starting point for a new shader.
- `model_uniforms.glsl` — demonstrates editable `float`/`vec4` uniforms
  (`intensity`, `tint`) with no lighting.
- `model_diagnostics.glsl` — outputs solid white; useful for isolating whether a
  problem is in geometry/transform setup or in shading.
- `model_textured.glsl` — displays `texture_diffuse1` unlit. Imported model materials
  supply it automatically; for primitives, select an image in the Uniforms panel.
- `model_pixel_lighting.glsl` — per-pixel ambient + diffuse + specular lighting
  using a face normal derived from screen-space derivatives (`dFdx`/`dFdy`).

**Category 2 — realistic Assimp materials**:

- `model_mega_material.glsl` — **recommended default shader** for any Assimp-imported
  model. Supports skeletal animation (with a static-model fallback), a PBR
  metallic-roughness workflow and classic Blinn-Phong (chosen automatically
  per material), and every material map Assimp/glTF can provide: base
  color/diffuse, normal, metalness, roughness, emissive, specular, and height.
  Falls back to the imported material's `Mat_Ka`/`Mat_Kd`/`Mat_Ks` colors for
  any channel with no texture. Uses one light in the scene pass.
- `legacy/*.glsl` — the shaders `model_mega_material.glsl` consolidates
  (`model_bone_animation.glsl`, `model_bone_animation_bump_mapping.glsl`,
  `model_bone_animation_material_only.glsl`, `model_bump_mapping.glsl`,
  `model_material_pixel_lighting.glsl`, `model_pbr_animation.glsl`), kept as reference
  examples of each individual feature in isolation.

**Category 3 — stylized/artistic Assimp materials**:

- `model_toon_material.glsl` — cel/toon shading: discrete lighting bands
  (`toonBands`) over the same data pipeline (bones + material maps) as
  `model_mega_material.glsl`.
- `model_rim_lighting_material.glsl` — Fresnel-style rim/silhouette highlight
  (`rimColor`/`rimPower`) over the same data pipeline.
- `model_hatching_material.glsl` — pencil sketch with irregular screen-space strokes,
  layered shadow hatching, graphite/paper grain and soft silhouette contours.
  Supports skeletal and node animation without UV or model-scale dependence.
  `hatchScale` is stroke spacing in pixels; adjust `strokeRoughness`,
  `paperGrain`, `outlineStrength` and the ink/paper colors in Uniforms.
  Material tint is off by default. Set the Render background to `(1, 0.88, 0.74)`
  for a matching paper color. This is a surface shader, not a full-scene
  outline/shadow postprocess; try it with the bundled animated Fox model.
  Literal scalar and vector GLSL uniform initializers now supply the initial
  editor values instead of generic colors/parameters. Existing compatible user
  values are still preserved when reloading; restart the editor to preview
  the shader's fresh defaults. Constant expressions and nested constructors are
  not evaluated by the editor's lightweight uniform discovery.
- `model_noise_distortion_material.glsl` — animated fractal-noise displacement,
  irregular dissolve holes and UV distortion, with skeletal/node animation and
  the same PBR/classic material texture slots as the mega shader. Adjust
  `distortionAmplitude`, `noiseScale`, `noiseSpeed`, `dissolveAmount` (0 intact,
  1 invisible), edge controls and `uvDistortion`. Noise advances with Play/Pause.
  Holes reveal the background; this is not background refraction. Use a
  subdivided mesh for displacement and scale the noise/amplitude to model units.
- `legacy/model_pbr_animation_artistic.glsl` — earlier artistic PBR variant with
  extra user-editable "art direction" uniforms (`artMetallicBoost`,
  `artRoughnessBoost`, `artRoughnessBias`, `artSpecularIntensity`,
  `artAlbedoTint`, `artAmbientBoost`, `artOpacityMultiplier`,
  `artNormalStrength`, `artEmissiveBoost`); kept as reference, not merged into
  the newer stylized shaders.

**Future effects:** baked ambient occlusion, SSAO and depth of field are not
implemented. Scene depth is available to the second pass, but adding these
effects still requires their own shaders and any additional inputs or passes.


### Keyframe animation and cameras

Imported models expose their Assimp animation clips in the `Render` panel's
`Animation` combo (`None` keeps the bind pose). The `Loop animation` checkbox
selects whether the clip restarts when its duration elapses or holds its final
keyframe.

Two kinds of animation are supported and handled differently:

- **Skeletal animation** is uploaded as `gBones[]`, exactly like Phoenix.
- **Node (object) animation** — a mesh that moves without a skeleton — is folded
  into that mesh's `model` matrix from its scene node's animated world
  transform, so `model` and `MVP` are per-mesh for such models. Skinned models
  are excluded from this, since `gBones` already bakes the node hierarchy in and
  applying it twice would double-transform the vertices.

The `Camera` combo selects which camera drives `view`, `projection` and
`uCameraPos`:

- `Free camera` (default) uses the interactive orbit/pan/zoom camera.
- Any other entry binds a camera authored inside the model. If that camera's
  node is keyframe-animated, the matrices and `uCameraPos` follow it every
  frame. While a model camera is active, orbit/pan/zoom input is ignored so the
  free camera's framing is preserved and restored untouched when you switch
  back.

Models without cameras show only `Free camera` plus a note saying the model has
no cameras.

`assets/models/KeyframeSamples/` contains two ready-to-use samples: a scene with
keyframe-animated objects and a scene with a keyframe-animated camera. See its
[README](assets/models/KeyframeSamples/README.md).

Orbit, pan and zoom move the **free camera** only; they never modify object
placement. Imported models always render at the transform authored in the file,
so a scene camera shows exactly the framing its author intended regardless of
how the free camera was moved beforehand.

### Instanced scenes

Model files frequently reference a single mesh from many scene nodes — either
because the scene reuses props, or because Assimp's `aiProcess_FindInstances`
merged identical meshes during import. ShaderEditor draws one instance per
`(mesh, node)` reference, so every copy appears at its own node transform. A
city scene made of repeated props may therefore issue several thousand draws
from only a few hundred distinct meshes.

To keep such scenes interactive, the renderer evaluates the node hierarchy once
per frame (not once per mesh), deduplicates materials at import time, and draws
meshes grouped by material so material uniforms and textures are bound once per
distinct material instead of once per mesh.

### Model info panel

`View > Model info` opens a read-only panel describing the currently loaded
model: name and source path, mesh/vertex/triangle/index/material counts, texture
slots by type and embedded-image count, skeleton and bone counts, every
animation clip with its duration and channel count, the model's cameras and
whether each is animated, and the bounding box and radius. The panel refreshes
automatically each time a model is loaded.

## Screenshots

| | |
|---|---|
| ![Textured primitive with a custom sampler2D texture](docs/screenshots/textured-primitive.png) Manually loading a texture onto a built-in primitive via `Load Image` | ![Toon/cel-shading material on a skinned animated model](docs/screenshots/toon-shader-animation.png) Toon/cel-shading material driving a skinned, animated Assimp model |
| ![Mega PBR material on an imported glTF car model](docs/screenshots/pbr-model.png) The bundled "mega" PBR shader rendering an imported glTF model (metallic-roughness, normal, and emissive maps) | ![Rim lighting material on an imported model](docs/screenshots/rim-lighting.png) Rim-lighting material variant on the same imported model |

## Project Layout

```text
src/      Application, workspace, rendering, and UI code
assets/   Bundled GLSL shader assets
tests/    Catch2 unit tests
specs/    Archived Spec Kit feature artifacts
```

## Dependencies

- CMake 3.27+
- A C++20 compiler
- OpenGL-capable desktop environment
- vcpkg with the following manifest dependencies:
  - `glad`
  - `glfw3`
  - `imgui[docking-experimental,glfw-binding,opengl3-binding]`
  - `glm`
  - `stb`
  - `assimp`

### Install vcpkg

If vcpkg is not already installed, clone it and bootstrap it once:

```powershell
git clone https://github.com/microsoft/vcpkg.git C:\tools\vcpkg
& C:\tools\vcpkg\bootstrap-vcpkg.bat
```

Set `VCPKG_ROOT` in each PowerShell session before configuring the project.
Use the existing installation path if vcpkg is already installed:

```powershell
$env:VCPKG_ROOT = "C:\tools\vcpkg"
```

The CMake preset uses this variable to locate the vcpkg toolchain. Dependencies
declared in `vcpkg.json` are installed automatically during configuration.

### Static library linking

The project links the vcpkg dependencies statically. The `default` CMake preset
uses the `x64-windows-static-md` triplet and sets `BUILD_SHARED_LIBS=OFF`, so the
executable does not require vcpkg DLLs such as `glfw3.dll` or `assimp-*.dll` at
runtime. The `-md` suffix intentionally keeps the MSVC runtime dynamic; Windows
system DLLs and the Visual C++ Redistributable are still runtime requirements.

If the build directory was previously configured with the dynamic
`x64-windows` triplet, remove it before configuring again so CMake and vcpkg do
not reuse the old library selection:

```powershell
Remove-Item -Recurse -Force build-vcpkg
cmake --preset default
```

## Build

### Configure

```powershell
$env:VCPKG_ROOT = "C:\tools\vcpkg"
cmake --preset default
```

Run the command from the repository root. If CMake reports that the vcpkg
toolchain cannot be found, verify that `VCPKG_ROOT` points to the directory
containing `scripts\buildsystems\vcpkg.cmake`, then configure again.

### Debug

```powershell
cmake --build --preset default
ctest --preset default
```

To include the OpenGL texture-rendering regression test, run on a desktop with
OpenGL 4.6 support:

```powershell
$env:SHADEREDITOR_TEST_OPENGL = "1"
ctest --preset default
Remove-Item Env:\SHADEREDITOR_TEST_OPENGL
```

Launch:

```powershell
build-vcpkg\Debug\shader_editor.exe
```

### Release

```powershell
cmake --build build-vcpkg --config Release
ctest --test-dir build-vcpkg -C Release --output-on-failure
```

Launch:

```powershell
build-vcpkg\Release\shader_editor.exe
```

### Visual Studio Code

Set `VCPKG_ROOT` before starting Visual Studio Code so the bundled CMake tasks
and the CMake Tools extension inherit it:

```powershell
$env:VCPKG_ROOT = "C:\tools\vcpkg"
code .
```

Then select the `default` configure preset and run `cmake-build` or `ctest`
from the Command Palette. The `Run Shader Editor` launch configuration builds
the Debug target before starting the application.

## How To Use

1. Launch the application.
2. Load the bundled example shaders or open a local Phoenix `.glsl` file.
3. Edit shader source in the `Shader Editor` panel.
4. Recompile with `Ctrl+Enter` or `Update Shader`.
5. Use `Open Model...` from the File menu or the Render panel to import a
   model. Use the `model` button to switch back to an imported model after
   selecting a primitive.
6. When the model contains animations, choose a clip from the `Animation`
   selector or choose `None` to show its bind pose.
7. Drag with the mouse over the preview:
   - Left button: orbit
   - Right button: pan
8. Edit user-controlled uniforms in the `Uniforms` panel. Engine-provided
   uniforms are documented in `Shader Help` and are not editable.
9. Check `Diagnostics` and `Shader Errors` when file, compile, or render issues occur.
10. Rearrange the dockable panels to fit the current workflow.

## Current Validation

The automated validation flow currently covers:

- `cmake --build --preset default`
- `ctest --preset default`
- `cmake --build build-vcpkg --config Release`
- `ctest --test-dir build-vcpkg -C Release --output-on-failure`

Manual validation steps are documented in
[`specs/archive/001-shader-editor/quickstart.md`](specs/archive/001-shader-editor/quickstart.md).
