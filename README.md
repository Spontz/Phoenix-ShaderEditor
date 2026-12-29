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
- Scene color, depth, mip pyramid and camera inputs for post-processing, so depth
  effects work at any scene scale
- Post-processing effects such as SSAO, depth of field, fog, comic outlines, a
  depth sonar, bloom, cinematic grading, CRT and more, plus debug views for the
  scene buffers
- Material debug shaders for normals, UVs, skinning weights, material textures
  and playback uniforms
- Two showcase models with animated cameras: a 427-style roadster and a night
  cyberpunk city
- 4x MSAA on the scene pass and mipmapped, anisotropically filtered model textures
- Editable runtime uniforms including `float`, `int`, `bool`, `vec2`, `vec3`,
  `vec4`, `mat2`, `mat3`, `mat4`, and `sampler2D`
- Mouse-driven preview navigation, like Blender's turntable
  - Left drag: orbit the free camera (horizontal around the world up axis,
    vertical around the camera's own horizontal axis, so the horizon stays level)
  - Right drag: pan the free camera along the screen axes
  - Mouse wheel: zoom
  - Navigation gizmo in the top-right corner of the Render image: shows the
    world axes (Y up, as in shaders); click an axis to view from it (click the
    facing axis to flip), or drag the gizmo to orbit
  - `Reset View`: restore the default framing
- Fly mode (`Fly mode (F)` button, or `F` with the Render panel focused): walk
  through models like in a game
  - Mouse looks around; `W`/`A`/`S`/`D` move, `E`/`Space` go up, `Q`/`C` go down
  - `Shift` moves faster, the mouse wheel changes the speed (scaled to the model
    size), `P` plays or pauses, `Esc` or `F` leaves
  - Starting from a model camera continues from its current view with the free
    camera; leaving keeps the view and orbits around the surface you look at
  - Requirements and limitations are recorded in the archived specification for
    [camera navigation](specs/archive/013-camera-navigation-roadster/spec.md)
- GLM-based math pipeline for preview transforms and uniform upload
- Phoenix-compatible engine-provided shader uniforms and vertex attributes
- Commented bundled shaders with default values for their editable uniforms:
  templates, a recommended "mega" material shader for any Assimp import (bones +
  PBR/Blinn-Phong + every material map), stylized variants and the legacy
  per-feature shaders (see "Bundled shaders" below and
  [assets/shaders/README.md](assets/shaders/README.md))
- Built-in primitives (plane/cube/torus/sphere/cylinder) and imported Assimp
  models share the same 7-attribute vertex layout, so any model shader can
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

Requirements and verification limitations are recorded in the archived
specifications for the [two-pass preview](specs/archive/011-post-processing/spec.md)
and the [depth effects and showcase](specs/archive/012-depth-effects-showcase/spec.md).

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
active. To restore the original appearance, open the pass-through shader again.

Both shader types use the Phoenix `#type vertex` / `#type fragment` format.
The post-processing vertex shader receives a full-screen triangle through
`layout(location = 0) in vec2 aPos` in clip space. UVs derived as
`aPos * 0.5 + 0.5` use OpenGL's bottom-left origin. These post-processing
uniforms are supplied automatically and are not editable:

| Uniform | Type | Value |
|---|---|---|
| `iChannel0` | `sampler2D` | Rendered scene color and alpha, including background |
| `iChannel1` | `sampler2D` | Scene window depth, 0–1; cleared background is 1 |
| `iChannel2` | `sampler2D` | Scene color with mipmaps; use `textureLod` for cheap wide blurs |
| `iResolution` | `vec3` | Framebuffer width, height in pixels and pixel aspect ratio 1 |
| `iTime` | `float` | Playback time in seconds, controlled by Play/Pause/Reset |
| `iProjection`, `iInverseProjection` | `mat4` | Projection of the camera that drew the scene |
| `iView`, `iInverseView` | `mat4` | World/view transforms of that camera |
| `iCameraRange` | `vec2` | Near and far clip distances |
| `iSceneDepthRange` | `vec2` | View distance of the nearest and farthest point of the scene bounds |
| `iSceneRadius` | `float` | Radius of the scene bounding sphere |

Window depth is non-linear, so do not use it directly as a distance. Recover the
view distance with `iProjection[3][2] / (depth * 2.0 - 1.0 + iProjection[2][2])`
and normalize it with `iSceneDepthRange` (or size effects with `iSceneRadius`) to
work with any scene scale, as the bundled depth effects do. Transparent surfaces
follow the existing depth-write behavior and may not appear in depth. Other
supported uniforms and image samplers are editable independently from the
material shader. The names are a superset inspired by
[Shadertoy](https://www.shadertoy.com/howto); Shadertoy `mainImage` and
multipass buffers are not supported.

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
correctly against either kind of render target. On primitives, material values
keep the shader defaults and the `has*` flags follow the textures you load by
hand, so material shaders use those images.

Declare and use these names in shader stages that need them. Other uniforms
declared by the shader are discovered after a successful compile and remain
editable from the `Uniforms` panel. For the full per-shader inventory of
uniform names, types and purposes, including post-processing examples and
legacy shaders, see [shader-uniforms.md](docs/shader-uniforms.md).

### Bundled shaders

All bundled shaders live in `assets/shaders/`. Each is a single `.glsl` file with
`#type vertex` and `#type fragment` sections, commented in English, and every
editable uniform has a default value. Model shaders (`model_*.glsl`) run on the
3D geometry; post-processing shaders (`post/post_*.glsl`) filter the whole
image. The full catalog is in [assets/shaders/README.md](assets/shaders/README.md)
and every uniform is listed in [docs/shader-uniforms.md](docs/shader-uniforms.md).

| Group | Shaders |
|---|---|
| Templates | `model_basic`, `model_textured`, `model_uniforms`, `model_pixel_lighting`, `model_diagnostics` |
| Materials | `model_mega_material` (**recommended**: PBR with environment lighting, or classic Blinn-Phong per material) |
| Stylized | `model_toon_material`, `model_rim_lighting_material`, `model_hatching_material`, `model_noise_distortion_material` |
| Model debug | `model_debug_normals`, `model_debug_uv`, `model_debug_skinning`, `model_debug_textures`, `model_debug_playback` |
| Legacy | `legacy/model_*`: individual features kept as reference |
| Depth effects | `post_ssao`, `post_depth_of_field`, `post_fog`, `post_comic`, `post_depth_contours` (sonar), `post_hologram`, `post_thermal` |
| Image effects | `post_bloom`, `post_cinematic`, `post_crt`, `post_glitch`, `post_oil_paint`, `post_pixel_art`, `post_ascii`, `post_edges`, `post_color_grade`, `post_night_vision`, `post_passthrough` |
| Post debug | `post_debug_depth`, `post_debug_normals`, `post_debug_buffers` |

### Showcase models

- [`assets/models/CobraRoadster/`](assets/models/CobraRoadster/README.md): a detailed
  427-style roadster with hero, orbit and detail cameras.
- [`assets/models/CyberpunkCity/`](assets/models/CyberpunkCity/README.md): a night city
  with animated traffic, a monorail, a holographic ring and three cameras.

Both are original procedural models generated with the Blender scripts in
`tools/blender/`. Open them with **File > Open Model...**, choose
`model_mega_material.glsl`, pick a camera in the Render panel and press **Play**.

### Rendering quality and performance

The scene pass uses 4x MSAA (when supported) and model textures use mipmaps with
anisotropic filtering. Uniform locations are cached and the bundled showcase
models are batched by material. On an integrated AMD GPU at 1280×720 most shader
combinations render in under 10 ms; wide gathers such as depth of field take up
to about 17 ms.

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

### Editor, materials and post-processing

| | |
|---|---|
| ![Textured plane with an image loaded by hand](docs/screenshots/textured.png)<br>`model_textured` showing an image loaded onto a primitive with `Load Image` | ![Sobel edges over the textured plane](docs/screenshots/textured+edges.png)<br>The same scene filtered by `post_edges` in the **Post-processing** tab |

### Roadster and animated models

| | |
|---|---|
| ![Roadster with screen space ambient occlusion](docs/screenshots/ssao.png)<br>Screen space ambient occlusion (`post_ssao`) | ![Roadster with depth of field](docs/screenshots/dof.png)<br>Depth of field with manual focus (`post_depth_of_field`) |
| ![Roadster with a comic book effect](docs/screenshots/comic.png)<br>Comic outlines and halftone dots (`post_comic`) | ![Roadster as an oil painting](docs/screenshots/oil2.png)<br>Oil painting (`post_oil_paint`) |
| ![Roadster as a hologram](docs/screenshots/hologram.png)<br>Hologram seen from the detail camera (`post_hologram`) | ![Roadster eroded by animated noise](docs/screenshots/deform+dof.png)<br>`model_noise_distortion_material` with depth of field |
| ![Edges of the noise distorted roadster](docs/screenshots/deform+edge.png)<br>Noise distortion filtered by `post_edges` | ![CesiumMan on a CRT screen](docs/screenshots/CRT.png)<br>Animated CesiumMan through `post_crt` |

### Cyberpunk city

| | |
|---|---|
| ![City flythrough with chromatic aberration](docs/screenshots/cinematic2.png)<br>Flythrough camera with strong chromatic aberration (`post_cinematic`) | ![City with extreme cinematic settings](docs/screenshots/cinematic.png)<br>`post_cinematic` pushed to extreme values |
| ![City seen with night vision](docs/screenshots/night%20vision.png)<br>Aerial camera with night vision (`post_night_vision`) | ![City as an oil painting](docs/screenshots/oil.png)<br>Aerial camera as an oil painting (`post_oil_paint`) |
| ![City in pixel art](docs/screenshots/pixel.png)<br>Pixel art with dithering (`post_pixel_art`) | |

## Project Layout

```text
src/      Application, workspace, rendering, and UI code
assets/   Bundled GLSL shaders and 3D models
tools/    Blender scripts that generate the showcase models
tests/    Catch2 unit tests
specs/    Spec Kit feature specifications (finished ones under specs/archive/)
docs/     Uniform reference and screenshots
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
- Optional: Blender 5.2, only to regenerate the showcase models with the scripts
  in `tools/blender/` (the generated `.glb` files are included in the repository)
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
   selector or choose `None` to show its bind pose. Pick a model camera in the
   `Camera` selector, if it has any, and press `Play`.
7. Drag with the mouse over the preview:
   - Left button: orbit
   - Right button: pan
   - Wheel: zoom

   Use the axis gizmo in the top-right corner for front, side or top views. With
   a model camera selected, the gizmo only shows its orientation.

   To explore from inside, for example the streets of `CyberpunkCity.glb`,
   choose `Camera_Street`, press `F` and move with `WASD` and the mouse. There is
   no collision detection, so you can fly through walls.
8. To filter the whole image, switch to the `Post-processing` tab, open a
   `post/post_*.glsl` file and press `Update Shader`. Open
   `post_passthrough.glsl` to remove the effect.
9. Edit user-controlled uniforms in the `Uniforms` panel (it follows the active
   tab). Engine-provided uniforms are documented in `Shader Help` and are not
   editable.
10. Check `Diagnostics` and `Shader Errors` when file, compile, or render issues occur.
11. Rearrange the dockable panels to fit the current workflow.

For a quick tour, open `CobraRoadster.glb` with `model_mega_material.glsl` and
`post_depth_of_field.glsl`, or `CyberpunkCity.glb` with `post_bloom.glsl`.

## Current Validation

The automated validation flow currently covers:

- `cmake --build --preset default`
- `ctest --preset default`
- `cmake --build build-vcpkg --config Release`
- `ctest --test-dir build-vcpkg -C Release --output-on-failure`

With `SHADEREDITOR_TEST_OPENGL=1` the tests also compile and render every bundled
shader, check the post-processing inputs (color, depth, camera, time and resize),
verify that imported materials do not carry over to primitives, and render
animated models. Without it, those OpenGL tests are skipped. The showcase models
are checked for animated cameras and PBR materials, and curved primitives for
outward normals.

Manual validation steps are documented in
[`specs/archive/001-shader-editor/quickstart.md`](specs/archive/001-shader-editor/quickstart.md).
The interactive controls of the newest effects and models have not been
verified manually yet.
