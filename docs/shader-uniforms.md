# Shader passes and uniform reference

## Two render passes

1. A **model shader** (`model_*.glsl`) renders a primitive or each imported mesh
   with the camera, vertex attributes and, where applicable, the mesh's animation
   and material. Color and depth go to textures (4x MSAA resolved).
2. A **post-processing shader** (`post/post_*.glsl`) draws one full-screen
   triangle sampling those textures. The editor UI is drawn afterwards and is not
   filtered.

Both use `#type vertex` and `#type fragment` in one GLSL file. The **Material**
and **Post-processing** tabs keep separate documents, undo histories and uniform
values. `post/post_passthrough.glsl` is loaded at startup.

Every editable non-sampler uniform in the bundled shaders declares a literal
default, which the Uniforms panel uses as its initial value. Samplers cannot have
GLSL initializers: the engine binds them or you load an image. Engine matrices,
bone arrays and built-ins are overwritten by the application.

## Model shader engine inputs

Vertex attributes: `aPos` (0), `aNormal` (1), `aTexCoords` (2), `aTangent` (3),
`aBiTangent` (4), `aBoneID` (5), `aBoneWeight` (6).

| Uniform | Type | Meaning |
|---|---|---|
| `MVP`, `model`, `view`, `projection` | `mat4` | Camera and per-mesh transforms (hidden in the panel). |
| `uCameraPos` | `vec3` | World position of the active camera (hidden). |
| `gBones` | `mat4[100]` | Skeletal transforms. |
| `t`, `tend`, `beat` | `float` | Playback seconds, section duration, beat phase. |
| `vpWidth`, `vpHeight`, `aspectRatio` | `float` | Render viewport. |
| `Mat_Ka`, `Mat_Kd`, `Mat_Ks` | `vec3` | Imported material colors. |
| `Mat_KsStrenght` | `float` | Specular strength (Phoenix spelling). |
| `metallicFactor`, `roughnessFactor`, `transmissionFactor`, `materialOpacity` | `float` | glTF factors. |
| `emissiveFactor` | `vec3` | Emissive color. |
| `hasDiffuseTexture`, `hasNormalMap`, `hasEmissiveTexture`, `hasSpecularMap`, `hasHeightMap`, `hasPbrTextures`, `hasPbrWorkflow` | `bool` | Which maps/workflow the material has. |
| `texture_<type>N` | `sampler2D` | Material slots: diffuse, specular, ambient, height, normal, emissive, shininess, ambientoclussion, metalness, roughness, unknown. |

Recognized values other than matrices are shown read-only. On primitives the
material values keep their shader defaults and the `has*` flags reflect the
images you load by hand.

## Model shader editable uniforms

| Shader | Editable uniforms |
|---|---|
| `model_mega_material` | `lightPosition`, `directionalLight`, `lightColor`, `lightIntensity`, `ambientStrength`, `skyColor`, `groundColor`, `exposure` |
| `model_toon_material` | `lightPosition`, `directionalLight`, `lightColor`, `ambientStrength`, `toonBands` (`int`), `shadowTint`, `highlightSize`, `outlineWidth` |
| `model_rim_lighting_material` | `lightPosition`, `directionalLight`, `lightColor`, `ambientStrength`, `rimColor`, `rimPower`, `rimStrength` |
| `model_hatching_material` | `lightPosition`, `directionalLight`, `lightColor`, `hatchScale`, `hatchWidth`, `hatchStrength`, `inkColor`, `paperColor`, `materialTint`, `strokeRoughness`, `paperGrain`, `outlineStrength`, `outlineWidth` |
| `model_noise_distortion_material` | `noiseScale`, `noiseSpeed`, `noiseOffset`, `distortionAmplitude`, `dissolveAmount`, `edgeWidth`, `edgeColor`, `edgeStrength`, `uvDistortion`, `lightPosition`, `directionalLight`, `lightColor`, `ambientStrength` |
| `model_basic` | `color` |
| `model_textured`, `model_diagnostics` | — |
| `model_uniforms` | `intensity`, `tint` (`vec4`), `gradientAmount` |
| `model_pixel_lighting` | `lightPosition`, `directionalLight`, `lightColor`, `objectColor`, `ambientColor`, `ambientStrength`, `diffuseStrength`, `specularStrength`, `shininess` |
| `model_debug_normals` | `mode` (`int`) |
| `model_debug_uv` | `checkerCount`, `showTileGrid` (`bool`) |
| `model_debug_skinning` | `selectedBone` (`int`) |
| `model_debug_textures` | `channel` (`int`) |
| `model_debug_playback` | `beatPulse` |
| `legacy/model_bone_animation` | `lightDirection` |
| `legacy/model_bone_animation_material_only` | `lightDirection` |
| `legacy/model_bone_animation_bump_mapping`, `legacy/model_bump_mapping` | `lightPosition`, `directionalLight`, `bumpStrength`, `shininess` |
| `legacy/model_material_pixel_lighting` | `lightPosition`, `directionalLight`, `lightColor`, `ambientStrength` |
| `legacy/model_pbr_animation` | `lightPosition`, `directionalLight`, `lightColor` |
| `legacy/model_pbr_animation_artistic` | `lightPosition`, `directionalLight`, `lightColor`, `artMetallicBoost`, `artRoughnessBoost`, `artRoughnessBias`, `artSpecularIntensity`, `artAlbedoTint`, `artAmbientBoost`, `artOpacityMultiplier`, `artNormalStrength`, `artEmissiveBoost` |

`directionalLight = true` treats `lightPosition` as a direction, so lighting works
at any model scale; set it to `false` for a point light.

## Post-processing inputs

The vertex input is `layout(location = 0) in vec2 aPos` (full-screen triangle).
`aPos * 0.5 + 0.5` gives UVs with OpenGL's bottom-left origin. These names are
reserved, read-only and must keep their types:

| Uniform | Type | Meaning |
|---|---|---|
| `iChannel0` | `sampler2D` | Scene color and alpha, including background. |
| `iChannel1` | `sampler2D` | Scene window depth `[0, 1]`; background is 1. |
| `iChannel2` | `sampler2D` | Scene color with mipmaps (generated only if used). |
| `iResolution` | `vec3` | Width, height, pixel aspect 1. |
| `iTime` | `float` | Same clock as material `t`. |
| `iProjection`, `iInverseProjection` | `mat4` | Scene camera projection. |
| `iView`, `iInverseView` | `mat4` | Scene camera view; `iInverseView[3].xyz` is its position. |
| `iCameraRange` | `vec2` | Near and far clip distances. |
| `iSceneDepthRange` | `vec2` | View distances bounding the scene. |
| `iSceneRadius` | `float` | Scene bounding-sphere radius. |

Depth recipes:

```glsl
// Distance along the view axis.
float viewDistance(float depth) {
    return iProjection[3][2] / (depth * 2.0 - 1.0 + iProjection[2][2]);
}
// 0 at the near side of the scene, 1 at the far side.
float sceneDepth(float depth) {
    return clamp((viewDistance(depth) - iSceneDepthRange.x) / (iSceneDepthRange.y - iSceneDepthRange.x), 0.0, 1.0);
}
// View / world position of a pixel.
vec4 view = iInverseProjection * vec4(uv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
view /= view.w;
vec3 world = (iInverseView * view).xyz;
```

The scene bounds come from the loaded model (in its first pose) or primitive.
Transparent materials do not write depth. The names are inspired by
[Shadertoy](https://www.shadertoy.com/howto); `mainImage` is not supported.

## Post-processing editable uniforms

| Shader | Editable uniforms |
|---|---|
| `post_passthrough` | — |
| `post_ssao` | `aoRadius`, `aoIntensity`, `aoBias`, `aoSamples` (`int`), `aoOnly` (`bool`) |
| `post_depth_of_field` | `autoFocus` (`bool`), `focusDistance`, `aperture`, `maxBlurPixels`, `blurSamples` (`int`) |
| `post_fog` | `fogColor`, `sunColor`, `sunDirection`, `fogDensity`, `fogStart`, `heightFalloff`, `backgroundFog`, `mistDrift` |
| `post_comic` | `lineWidth`, `depthSensitivity`, `creaseSensitivity`, `colorLevels` (`int`), `halftoneSize`, `inkColor`, `paperTint` |
| `post_depth_contours` | `contourColor`, `contourCount` (`int`), `contourWidth`, `contourStrength`, `contourSpeed`, `darkening` |
| `post_hologram` | `hologramColor`, `scanlineSpacing`, `flicker`, `glitchAmount`, `rimWidth` |
| `post_thermal` | `proximityHeat`, `sensorBlur`, `noiseAmount` |
| `post_bloom` | `threshold`, `intensity`, `spread`, `vignette` |
| `post_cinematic` | `aberration`, `grading`, `contrast`, `vignette`, `grain`, `aspectBars` |
| `post_crt` | `curvature`, `scanlineStrength`, `maskStrength`, `colorBleed`, `brightness` |
| `post_glitch` | `amount`, `blockSize`, `speed` |
| `post_night_vision` | `gain`, `noiseAmount`, `eyepieceSize` |
| `post_oil_paint` | `brushRadius` (`int`), `brushSpacing`, `saturation` |
| `post_pixel_art` | `pixelSize`, `colorLevels` (`int`), `dithering` |
| `post_ascii` | `cellHeight`, `inkColor`, `paperColor`, `colorAmount` |
| `post_edges` | `edgeStrength`, `edgeColor`, `sourceAmount` |
| `post_color_grade` | `tint`, `saturation`, `contrast` |
| `post_debug_depth` | `mode` (`int`) |
| `post_debug_normals` | `worldSpace` (`bool`) |
| `post_debug_buffers` | `mipLevel` |
