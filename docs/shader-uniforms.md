# Shader passes and uniform reference

## Two render passes

1. A **model shader** (`model_*.glsl`) renders a primitive or each imported
   model mesh using the camera, vertex attributes and, where applicable, the
   mesh's animation and material. Its output and the Render background are
   written to scene color and depth textures.
2. A **post-processing shader** (`post/post_*.glsl`) renders a full-screen
   triangle, sampling those textures to produce the final Render image.
   The editor UI is drawn separately and is not filtered.

Both use `#type vertex` and `#type fragment` in one GLSL file. Select the
corresponding **Material** or **Post-processing** tab to edit, load, save,
compile and adjust its uniforms. The documents, undo histories and user
uniform values are independent. `post/post_passthrough.glsl` is loaded at
startup; open it again to remove a post effect.

The `model_` and `post_` prefixes replace the former unprefixed bundled
filenames. External shader files do not need a prefix. Some archived
specifications still use the original filenames as historical references.

## Model shader inputs

The standard vertex layout uses locations 0–6 for position, normal, UV,
tangent, bitangent, bone IDs and bone weights. Not every shader consumes
every attribute.

| Automatic uniform | Type | Source and meaning |
|---|---|---|
| `MVP` | `mat4` | Projection × view × per-mesh model matrix. |
| `model` | `mat4` | Per-mesh model transform, including node animation when applicable. |
| `view`, `projection` | `mat4` | Active free or model camera matrices. |
| `uCameraPos` | `vec3` | World-space position of the active camera. |
| `gBones` | `mat4[]` | Skeletal transforms; bundled skinning shaders declare 100 entries. |
| `t`, `tend`, `beat` | `float` | Playback seconds, section duration and normalized beat phase. |
| `vpWidth`, `vpHeight`, `aspectRatio` | `float` | Render framebuffer size and width/height ratio. |
| `Mat_Ka`, `Mat_Kd`, `Mat_Ks` | `vec3` | Imported mesh ambient, diffuse and specular colors. |
| `Mat_KsStrenght` | `float` | Imported mesh specular strength; spelling follows Phoenix. |
| `metallicFactor`, `roughnessFactor` | `float` | Imported metallic and roughness factors. |
| `transmissionFactor`, `materialOpacity` | `float` | Imported transmission and opacity factors. |
| `emissiveFactor` | `vec3` | Imported emissive color. |
| `hasDiffuseTexture`, `hasNormalMap`, `hasEmissiveTexture`, `hasSpecularMap`, `hasHeightMap`, `hasPbrTextures`, `hasPbrWorkflow` | `bool` | Imported material texture presence and PBR workflow flags. |
| `texture_diffuseN`, `texture_specularN`, `texture_ambientN`, `texture_heightN`, `texture_normalN`, `texture_emissiveN`, `texture_shininessN`, `texture_ambientoclussionN`, `texture_metalnessN`, `texture_roughnessN`, `texture_unknownN` | `sampler2D` | Imported texture slots, with a 1-based `N`; `ambientoclussion` is the engine's exact spelling. |

Only declared uniforms are relevant. The matrices and camera position are
hidden from the Uniforms panel; the other recognized auto values are
read-only. Material colors, factors, flags and model textures are supplied
per imported mesh, not as imported data for built-in primitives. Samplers
are also exposed for manual image selection on primitives; when drawing an
imported model its material texture bindings take precedence. Animation
uniforms are meaningful for animated models; a shader must implement the
appropriate skinning or static fallback.

### Uniforms declared by the bundled model shaders

In the table, `T` means `MVP`, `model`, `uCameraPos`; `B` means
`gBones[100]`. `P` means `texture_diffuse1`, `texture_metalness1`,
`texture_roughness1`, `texture_normal1`, `texture_emissive1`,
`hasDiffuseTexture`, `hasPbrTextures`, `hasNormalMap`, `hasEmissiveTexture`,
`Mat_Kd`, `metallicFactor`, `roughnessFactor`, `emissiveFactor`,
`transmissionFactor` and `materialOpacity`. Types and meanings are in the
tables above and below. A texture listed under automatic inputs can also be
selected manually for a primitive.

| Model shader | Automatic and material inputs declared | Editable inputs declared |
|---|---|---|
| `model_basic.glsl` | `MVP` | `color` |
| `model_diagnostics.glsl` | `MVP` | — |
| `model_uniforms.glsl` | `MVP` | `intensity`, `tint` (`vec4`) |
| `model_textured.glsl` | `MVP`, `texture_diffuse1` | — |
| `model_pixel_lighting.glsl` | `MVP`, `uCameraPos` | `lightPosition`, `lightColor`, `objectColor`, `ambientColor`, `ambientStrength`, `diffuseStrength`, `specularStrength`, `shininess` |
| `model_toon_material.glsl` | `T`, `B`, `texture_diffuse1`, `hasDiffuseTexture`, `Mat_Kd`, `Mat_Ka` | `lightPosition`, `lightColor`, `ambientStrength`, `toonBands` |
| `model_rim_lighting_material.glsl` | `T`, `B`, `texture_diffuse1`, `hasDiffuseTexture`, `Mat_Kd`, `Mat_Ka` | `lightPosition`, `lightColor`, `ambientStrength`, `rimColor`, `rimPower` |
| `model_hatching_material.glsl` | `T`, `B`, `texture_diffuse1`, `hasDiffuseTexture`, `Mat_Kd` | `lightPosition`, `lightColor`, `hatchScale`, `hatchWidth`, `hatchStrength`, `inkColor`, `paperColor`, `materialTint`, `strokeRoughness`, `paperGrain`, `outlineStrength`, `outlineWidth` |
| `model_mega_material.glsl` | `T`, `B`, `P`, `texture_specular1`, `texture_height1`, `hasSpecularMap`, `hasHeightMap`, `hasPbrWorkflow`, `Mat_Ka`, `Mat_Ks`, `Mat_KsStrenght` | `lightPosition`, `lightColor`, `ambientStrength` |
| `model_noise_distortion_material.glsl` | `T`, `B`, `P`, `t`, `texture_specular1`, `texture_height1`, `hasSpecularMap`, `hasHeightMap`, `hasPbrWorkflow`, `Mat_Ka`, `Mat_Ks`, `Mat_KsStrenght` | `noiseScale`, `noiseSpeed`, `noiseOffset`, `distortionAmplitude`, `dissolveAmount`, `edgeWidth`, `edgeColor`, `edgeStrength`, `uvDistortion`, `lightPosition`, `lightColor`, `ambientStrength` |
| `legacy/model_bone_animation.glsl` | `MVP`, `model`, `B`, `t`, `texture_diffuse1` | `lightDirection` |
| `legacy/model_bone_animation_bump_mapping.glsl` | `T`, `B`, `texture_diffuse1`, `texture_normal1`, `hasNormalMap` | `lightPosition`, `bumpStrength`, `shininess` |
| `legacy/model_bone_animation_material_only.glsl` | `T`, `B`, `Mat_Ka`, `Mat_Kd`, `Mat_Ks`, `Mat_KsStrenght` | `lightDirection` |
| `legacy/model_bump_mapping.glsl` | `T`, `texture_diffuse1`, `texture_normal1`, `hasNormalMap` | `lightPosition`, `bumpStrength`, `shininess` |
| `legacy/model_material_pixel_lighting.glsl` | `T`, `Mat_Ka`, `Mat_Kd`, `Mat_Ks`, `Mat_KsStrenght` | `lightPosition`, `lightColor`, `ambientStrength` |
| `legacy/model_pbr_animation.glsl` | `T`, `B`, `P` | `lightPosition`, `lightColor` |
| `legacy/model_pbr_animation_artistic.glsl` | `T`, `B`, `P` | `lightPosition`, `lightColor`, `artMetallicBoost`, `artRoughnessBoost`, `artRoughnessBias`, `artSpecularIntensity`, `artAlbedoTint`, `artAmbientBoost`, `artOpacityMultiplier`, `artNormalStrength`, `artEmissiveBoost` |

### Editable model controls

These are ordinary uniforms, not engine-provided material data. Where a
shader declares a supported literal initializer, the editor uses it as the
default; otherwise it supplies an editor default. A compatible previously
edited value may be preserved when a shader is updated.

| Uniforms | Type | Meaning |
|---|---|---|
| `color`, `objectColor`, `ambientColor` | `vec3` | Flat color, lit object color and ambient light color, respectively. |
| `intensity` | `float` | Multiplier in `model_uniforms.glsl`. |
| `tint` | `vec4` | Color and alpha in `model_uniforms.glsl`. |
| `lightPosition`, `lightDirection`, `lightColor` | `vec3` | Light position, direction or color, as used by the particular shader. |
| `ambientStrength`, `diffuseStrength`, `specularStrength` | `float` | Intensity of the corresponding lighting component. |
| `shininess` | `float` | Specular highlight exponent. |
| `bumpStrength` | `float` | Normal-map strength. |
| `toonBands` | `int` | Number of toon lighting bands. |
| `rimColor`, `rimPower` | `vec3`, `float` | Rim color and Fresnel exponent. |
| `hatchScale`, `hatchWidth`, `hatchStrength` | `float` | Pencil stroke spacing in pixels, width and strength. |
| `inkColor`, `paperColor` | `vec3` | Pencil ink and paper colors. |
| `materialTint`, `strokeRoughness`, `paperGrain` | `float` | Material tint amount, stroke irregularity and paper grain. |
| `outlineStrength`, `outlineWidth` | `float` | Approximate silhouette intensity and width. |
| `noiseScale`, `noiseSpeed` | `float` | Noise frequency and playback speed. |
| `noiseOffset` | `vec3` | Noise field offset. |
| `distortionAmplitude`, `dissolveAmount` | `float` | Vertex displacement in model units and erosion threshold. |
| `edgeWidth`, `edgeStrength`, `edgeColor` | `float`, `float`, `vec3` | Erosion-edge width, intensity and color. |
| `uvDistortion` | `float` | Noise displacement of material texture coordinates. |
| `artMetallicBoost`, `artRoughnessBoost`, `artRoughnessBias` | `float` | Artistic adjustments to metallic and roughness values. |
| `artSpecularIntensity`, `artAmbientBoost`, `artEmissiveBoost` | `float` | Artistic specular, ambient and emissive intensity adjustments. |
| `artAlbedoTint` | `vec3` | Artistic albedo color tint. |
| `artOpacityMultiplier`, `artNormalStrength` | `float` | Artistic opacity multiplier and normal-map strength. |

## Post-processing shader inputs

The vertex input is `layout(location = 0) in vec2 aPos`, a full-screen
triangle in clip space. UVs computed as `aPos * 0.5 + 0.5` use OpenGL's
bottom-left origin. These names are reserved and cannot be changed in the
Uniforms panel:

| Uniform | Type | Meaning |
|---|---|---|
| `iChannel0` | `sampler2D` | Scene color and alpha, including the Render background. |
| `iChannel1` | `sampler2D` | Scene window depth in `[0, 1]`; cleared background is 1. |
| `iResolution` | `vec3` | Framebuffer width, height, and pixel aspect ratio 1. |
| `iTime` | `float` | The same playback clock as material `t`, in seconds. |

Perspective depth is non-linear and is not a world-space distance.
Transparent meshes follow the existing depth-write behavior and may not
appear in depth. Color and depth have matching dimensions. Names and types
are inspired by [Shadertoy](https://www.shadertoy.com/howto), but `iChannel1`
is specifically scene depth here; `mainImage` and other Shadertoy inputs are
not automatically supported. User-declared uniforms and image samplers are
independent of those in the material shader.

| Post shader | Automatic uniforms declared | Editable uniforms declared |
|---|---|---|
| `post/post_passthrough.glsl` | `iChannel0` | — |
| `post/post_color_grade.glsl` | `iChannel0` | `tint` (`vec3`): color multiplier; `saturation` (`float`): color saturation |
| `post/post_edges.glsl` | `iChannel0`, `iResolution` | `edgeStrength` (`float`): Sobel edge intensity |
| `post/post_ascii.glsl` | `iChannel0`, `iResolution` | `cellHeight` (`float`): character cell height in pixels; `inkColor`, `paperColor` (`vec3`): glyph and background colors |
| `post/post_depth_contours.glsl` | `iChannel0`, `iChannel1`, `iTime` | `contourColor` (`vec3`): line color; `contourSpacing`, `contourWidth`, `contourStrength`, `contourSpeed` (`float`): spacing, width, opacity and animation speed |

The depth-contour example animates topographic lines over surfaces while
preserving the background. Spacing is measured on an artistic reciprocal
window-depth scale, not in world units, and may need adjustment for another
camera or distance. Zero speed stops the animation; zero strength restores
the original image. Transparent surfaces that do not write depth may not
receive the effect. A custom uniform can be declared with the same name as a
material user uniform without sharing its value.
