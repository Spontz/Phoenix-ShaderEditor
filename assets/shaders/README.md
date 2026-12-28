# Catálogo de shaders (`assets/shaders/`)

Los archivos `model_*.glsl` son shaders de la primera pasada para modelos y
primitivas; `post/post_*.glsl` procesa la imagen completa en la segunda.
El catálogo de uniforms por archivo está en
[docs/shader-uniforms.md](../../docs/shader-uniforms.md). Las especificaciones
archivadas conservan los nombres históricos anteriores al prefijo.

Este proyecto organiza sus shaders de modelo en tres categorías. Consulta también
[specs/archive/008-mega-shader-pbr-lighting/contracts/shader-catalog.md](/specs/archive/008-mega-shader-pbr-lighting/contracts/shader-catalog.md)
para el contrato de diseño original.

## Postprocesado

La carpeta `post/` contiene shaders de segunda pasada. Abre uno en la pestaña
**Post-processing** y pulsa **Update Shader**; el shader de la pestaña
**Material** sigue dibujando el modelo antes del filtro. `post_passthrough.glsl`
restaura la imagen original; `post_color_grade.glsl`, `post_edges.glsl`,
`post_ascii.glsl` y `post_depth_contours.glsl` son ejemplos editables.

Los shaders reciben `iChannel0` (color), `iChannel1` (profundidad de ventana
OpenGL no lineal), `iResolution` (ancho, alto, 1) e `iTime` (reloj de
reproducción). La imagen incluye el fondo del Render pero no la interfaz.
La profundidad transparente conserva las limitaciones del render existente.
Consulta el README principal para el contrato y los tipos de uniforms.

### Contornos animados de profundidad

Abre `post/post_depth_contours.glsl` en **Post-processing** y pulsa
**Update Shader**. Dibuja líneas cian como un mapa topográfico sobre las
superficies, utilizando la profundidad de `iChannel1`; el fondo queda intacto.
Pulsa **Play** para animarlas o **Pause** para congelarlas.
En **Uniforms**, ajusta `contourColor`, `contourSpacing`, `contourWidth`,
`contourStrength` y `contourSpeed`. Una velocidad 0 detiene el desplazamiento
y una intensidad 0 conserva el color original. La separación usa una escala
artística de profundidad de ventana no lineal, no unidades del mundo; puede
requerir ajuste con otras cámaras o distancias. Las superficies transparentes
que no escriben profundidad pueden no recibir el efecto.

## Categoría 1 — Aprendizaje / plantilla

Shaders simples usados como ejemplo pedagógico o plantilla de partida; no dependen de datos de
material Assimp ni de bones.

| Archivo | Propósito |
|---|---|
| `model_basic.glsl` | Shader mínimo de color plano; plantilla base del editor. |
| `model_textured.glsl` | Ejemplo de muestreo de una textura simple. |
| `model_pixel_lighting.glsl` | Ejemplo de iluminación por píxel con una luz, sin material Assimp. |
| `model_diagnostics.glsl` | Visualización de normales/UVs/otros buffers para depuración. |
| `model_uniforms.glsl` | Ejemplo de uso de uniforms variados (tiempo, resolución, etc.). |

## Categoría 2 — Materiales Assimp realistas

| Archivo | Propósito |
|---|---|
| `model_mega_material.glsl` | **Shader recomendado por defecto** para dibujar cualquier modelo importado por Assimp. Soporta bones (con fallback estático), PBR metallic-roughness y Blinn-Phong clásico (selección automática por material), y todos los mapas: base color/diffuse, normal, metalness, roughness, emissive, specular, height. Usa colores de material (`Mat_Ka/Kd/Ks`) cuando no hay textura para un canal. Una luz en la pasada de escena. |
| `legacy/model_bone_animation.glsl` | (Consolidado en `model_mega_material.glsl`.) Skinning + iluminación básica sin mapas PBR. Conservado como referencia. |
| `legacy/model_bone_animation_bump_mapping.glsl` | (Consolidado.) Skinning + normal mapping sin PBR. |
| `legacy/model_bone_animation_material_only.glsl` | (Consolidado.) Skinning + solo colores de material, sin texturas. |
| `legacy/model_bump_mapping.glsl` | (Consolidado.) Normal mapping sin bones. |
| `legacy/model_material_pixel_lighting.glsl` | (Consolidado.) Blinn-Phong clásico por píxel con colores de material. |
| `legacy/model_pbr_animation.glsl` | (Consolidado.) Precursor directo de `model_mega_material.glsl`; PBR completo + bones, pero sin specular/height map dedicados. |

## Categoría 3 — Materiales Assimp estilizados / artísticos

| Archivo | Propósito |
|---|---|
| `model_toon_material.glsl` | Cel shading: bandas discretas de iluminación (`toonBands`) sobre el mismo pipeline de datos (bones + mapas) que `model_mega_material.glsl`. |
| `model_rim_lighting_material.glsl` | Realce de silueta tipo Fresnel (`rimColor`/`rimPower`) sobre el mismo pipeline de datos. |
| `model_hatching_material.glsl` | Dibujo a lápiz: trazos irregulares con presión y grano de grafito, cuatro capas según la sombra, contornos suaves y papel cálido. Soporta animación por bones y nodos. El rayado se dibuja en coordenadas de pantalla como sobre una hoja, sin depender de UVs ni del tamaño del modelo. |
| `model_noise_distortion_material.glsl` | Distorsión y erosión por ruido fractal 3D animado: deforma la geometría, distorsiona UVs y abre huecos irregulares. Bones/nodos, materiales PBR o clásicos y mapas diffuse, normal, height, metallic/roughness, specular y emissive. |
| `legacy/model_pbr_animation_artistic.glsl` | Variante artística previa de PBR; conservada como referencia, sin fusionar con los shaders estilizados nuevos. |

### Hatching

Abre `model_hatching_material.glsl` y un modelo como `assets/models/Fox/Fox.glb`.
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

Abre `model_noise_distortion_material.glsl` con una esfera o un modelo texturizado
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
  una textura AO horneada es un canal adicional de material. Candidato para una spec
  futura que extienda `model_mega_material.glsl` con un uniform `hasAmbientOcclusionMap` /
  `texture_ambientoclussion1`.
- **SSAO en tiempo real** y **Bokeh/Depth of Field**: aún no se implementan.
  La segunda pasada ya dispone de profundidad sampleable; cada efecto requiere
  además su propio shader y, según el diseño, otras entradas o pasadas.
