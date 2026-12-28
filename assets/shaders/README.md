# Catálogo de shaders (`assets/shaders/`)

Este proyecto organiza sus shaders en tres categorías. Consulta también
[specs/archive/008-mega-shader-pbr-lighting/contracts/shader-catalog.md](/specs/archive/008-mega-shader-pbr-lighting/contracts/shader-catalog.md)
para el contrato de diseño original.

## Categoría 1 — Aprendizaje / plantilla

Shaders simples usados como ejemplo pedagógico o plantilla de partida; no dependen de datos de
material Assimp ni de bones.

| Archivo | Propósito |
|---|---|
| `basic.glsl` | Shader mínimo de color plano; plantilla base del editor. |
| `textured.glsl` | Ejemplo de muestreo de una textura simple. |
| `pixel_lighting.glsl` | Ejemplo de iluminación por píxel con una luz, sin material Assimp. |
| `diagnostics.glsl` | Visualización de normales/UVs/otros buffers para depuración. |
| `uniforms.glsl` | Ejemplo de uso de uniforms variados (tiempo, resolución, etc.). |

## Categoría 2 — Materiales Assimp realistas

| Archivo | Propósito |
|---|---|
| `mega_material.glsl` | **Shader recomendado por defecto** para dibujar cualquier modelo importado por Assimp. Soporta bones (con fallback estático), PBR metallic-roughness y Blinn-Phong clásico (selección automática por material), y todos los mapas: base color/diffuse, normal, metalness, roughness, emissive, specular, height. Usa colores de material (`Mat_Ka/Kd/Ks`) cuando no hay textura para un canal. Una única pasada de render, una luz. |
| `legacy/bone_animation.glsl` | (Consolidado en `mega_material.glsl`.) Skinning + iluminación básica sin mapas PBR. Conservado como referencia. |
| `legacy/bone_animation_bump_mapping.glsl` | (Consolidado.) Skinning + normal mapping sin PBR. |
| `legacy/bone_animation_material_only.glsl` | (Consolidado.) Skinning + solo colores de material, sin texturas. |
| `legacy/bump_mapping.glsl` | (Consolidado.) Normal mapping sin bones. |
| `legacy/material_pixel_lighting.glsl` | (Consolidado.) Blinn-Phong clásico por píxel con colores de material. |
| `legacy/pbr_animation.glsl` | (Consolidado.) Precursor directo de `mega_material.glsl`; PBR completo + bones, pero sin specular/height map dedicados. |

## Categoría 3 — Materiales Assimp estilizados / artísticos

| Archivo | Propósito |
|---|---|
| `toon_material.glsl` | Cel shading: bandas discretas de iluminación (`toonBands`) sobre el mismo pipeline de datos (bones + mapas) que `mega_material.glsl`. |
| `rim_lighting_material.glsl` | Realce de silueta tipo Fresnel (`rimColor`/`rimPower`) sobre el mismo pipeline de datos. |
| `hatching_material.glsl` | Dibujo a lápiz: trazos irregulares con presión y grano de grafito, cuatro capas según la sombra, contornos suaves y papel cálido. Soporta animación por bones y nodos. El rayado se dibuja en coordenadas de pantalla como sobre una hoja, sin depender de UVs ni del tamaño del modelo. |
| `noise_distortion_material.glsl` | Distorsión y erosión por ruido fractal 3D animado: deforma la geometría, distorsiona UVs y abre huecos irregulares. Bones/nodos, materiales PBR o clásicos y mapas diffuse, normal, height, metallic/roughness, specular y emissive. |
| `legacy/pbr_animation_artistic.glsl` | Variante artística previa de PBR; conservada como referencia, sin fusionar con los shaders estilizados nuevos. |

### Hatching

Abre `hatching_material.glsl` y un modelo como `assets/models/Fox/Fox.glb`.
Selecciona una animación del modelo y pulsa **Play**; también funciona con modelos
estáticos y primitivas. En **Uniforms**, ajusta `hatchScale` (separación en
píxeles: menor valor produce más trazos), `hatchWidth` (grosor), `hatchStrength`
(intensidad), `strokeRoughness` (irregularidad), `paperGrain`, `outlineStrength`
y `outlineWidth`. `inkColor` y `paperColor` controlan el lápiz y el papel.
`materialTint` vale 0 por defecto para evitar que las texturas oculten el dibujo;
1 recupera el tinte del material. El rayado aumenta en las zonas que no miran
hacia `lightPosition`, sin ruido animado que provoque parpadeo.

El shader afecta solo a las superficies: para integrar el fondo, configura el
color del Render a `(1.0, 0.88, 0.74)`. No es un postproceso: no dibuja trazos
en el fondo ni detecta aristas entre objetos o sombras proyectadas. Los contornos
se aproximan con la normal y la dirección de cámara.

### Distorsión por ruido

Abre `noise_distortion_material.glsl` con una esfera o un modelo texturizado
(por ejemplo Fox) y pulsa **Play**. El uniform automático `t` anima el ruido;
la animación del modelo funciona independientemente al seleccionar su clip.

- `distortionAmplitude`: desplazamiento en unidades del modelo; 0 lo desactiva.
- `noiseScale`: frecuencia espacial. Para modelos grandes como Fox, reduce este
  valor (por ejemplo 0.03) y aumenta la amplitud si buscas deformación visible.
- `noiseSpeed` y `noiseOffset`: velocidad y posición del campo de ruido.
- `dissolveAmount`: 0 conserva toda la superficie; 1 la elimina por completo.
  Prueba 0.4–0.6 para bordes fragmentados como en la referencia.
- `edgeWidth`, `edgeColor`, `edgeStrength`: borde de las zonas erosionadas.
- `uvDistortion`: distorsión de todos los mapas del material; 0 mantiene sus UVs.

El ruido se evalúa en el espacio de reposo del modelo y sigue su skinning.
Los huecos dejan ver el fondo u otra geometría, sin escribir profundidad.
No es refracción ni un postproceso que distorsione el fondo: la imagen de
referencia incluye una pared detrás que debe existir en la escena. El editor
muestra un único modelo y un fondo de color. El desplazamiento necesita
geometría subdividida; la erosión se calcula por píxel y no requiere teselación.
Los bounds de cámara siguen siendo los del modelo original: una amplitud muy
grande puede necesitar ajustar el encuadre.

## Notas de alcance futuro (no implementado)

- **Ambient occlusion horneado** (textura AO precalculada, `aiTextureType_AMBIENT_OCCLUSION`):
  viable sin cambios de arquitectura de render (el `PreviewRenderer` ya dibuja en una única
  pasada; una textura de AO horneada es solo una textura más a samplear). Candidato para una spec
  futura que extienda `mega_material.glsl` con un uniform `hasAmbientOcclusionMap` /
  `texture_ambientoclussion1`.
- **SSAO en tiempo real** y **Bokeh/Depth of Field**: requieren un depth attachment sampleable
  (textura, no renderbuffer) y un segundo pase de post-proceso; fuera de alcance mientras
  `PreviewRenderer` mantenga su arquitectura de un único framebuffer/una única pasada.
