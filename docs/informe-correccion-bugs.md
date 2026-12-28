# Informe de corrección de bugs

Este informe describe los problemas corregidos en las últimas revisiones del
editor, las causas identificadas, los cambios y su comprobación. Los fragmentos
recogen las partes principales; el diff completo puede consultarse con
`git diff`.

## 1. El editor volvía al principio al intentar desplazarse

**Síntoma:** al abrir determinados shaders, como `model_toon_material.glsl`, el
scroll vertical regresaba arriba y dificultaba la edición.

**Causa:** el texto del documento se comparaba directamente con el texto
devuelto por `TextEditor`. El widget normaliza los finales de línea y añade un
salto de línea final, por lo que ambos textos podían diferir sin que el usuario
hubiera editado nada. En cada fotograma se llamaba de nuevo a `SetText`, que
restablece el desplazamiento y el historial de deshacer.

**Solución:** mantener por separado el último texto del documento mostrado y
la representación normalizada del widget. Solo se vuelve a cargar el widget
cuando cambia el documento, y solo se actualiza el documento cuando cambia el
texto del editor.

Archivos: `src/ui/panels/ShaderEditorPanel.cpp` y
`src/app/application/Application.cpp`.

```cpp
if (!displayedSource_ || *displayedSource_ != source) {
    editor.SetText(source);
    displayedSource_ = source;
    editorText_ = editor.GetText();
}
```

```cpp
const std::string text = editor.GetText();
if (text != editorText_) {
    editorText_ = text;
    displayedSource_ = text;
    controller_.editorState().updateSource(text);
}
```

**Comprobación:** `test_workspace_models.cpp` comprueba documentos con CRLF y
sin salto final, edición y cambio de documento, sin marcar como editada una
carga intacta.

## 2. `model_textured.glsl` no usaba la textura del modelo

**Síntoma:** un modelo con textura podía aparecer negro al utilizar
`model_textured.glsl`.

**Causa:** el shader pedía `imageTexture`, mientras que el importador y el
renderizador exponen la textura difusa del material con el nombre Phoenix
`texture_diffuse1`.

**Solución:** hacer que el shader use el mismo sampler que el material:

```glsl
uniform sampler2D texture_diffuse1;
FragColor = texture(texture_diffuse1, vUv);
```

El sampler sigue disponible en el panel Uniforms para seleccionar una imagen
al renderizar primitivas.

**Comprobación:** `test_example_shaders.cpp` contrasta el sampler con las
texturas embebidas de Fox. `test_render_session.cpp` renderiza Fox con el
shader y comprueba que la imagen contiene píxeles coloreados.

## 3. Las texturas podían sobrescribirse entre unidades OpenGL

**Síntoma:** un material con varias texturas podía mostrar imágenes
incorrectas o negras, especialmente al cargarlas por primera vez.

**Causa:** subir una textura nueva la enlaza inmediatamente a la unidad activa.
Antes se elegía la unidad después de subirla y también se reutilizaban unidades
que ya pertenecían a samplers editables del shader.

**Solución:** `PreviewRenderer::applyUniforms` devuelve la primera unidad libre
y los materiales empiezan a partir de ella. Además, se activa la unidad
correspondiente antes de resolver o subir cada textura.

Archivo: `src/rendering/opengl/PreviewRenderer.cpp`.

```cpp
const int firstMaterialTextureUnit = applyUniforms(program_, session, uniforms);
// ...
bindMeshMaterial(mesh.material, program_, firstMaterialTextureUnit);
```

```cpp
glActiveTexture(GL_TEXTURE0 + textureUnit);
GLuint texture = slot.glTextureId;
if (texture == 0) {
    texture = slot.embeddedImageData.empty() ? textureForPath(slot.sourcePath)
                                             : textureForEmbeddedData(slot.embeddedImageData);
    slot.glTextureId = texture;
}
```

**Comprobación:** una prueba OpenGL renderiza simultáneamente texturas roja y
verde y comprueba los canales resultantes por píxel.

## 4. La cámara y el modo de animación se reiniciaban al actualizar el shader

**Síntoma:** cambiar un uniform o actualizar el shader podía volver a la
cámara libre y activar de nuevo el bucle de animación.

**Causa:** `updatePreview` crea una nueva sesión de render. El controlador
restauraba parte de la sesión anterior, pero olvidaba `activeCameraIndex` y
`animationLoopMode`.

**Solución:** conservar ambos valores al sustituir la sesión:

```cpp
const auto previousAnimationLoopMode = renderSession_.animationLoopMode;
const auto previousActiveCameraIndex = renderSession_.activeCameraIndex;
// ...
renderSession_.animationLoopMode = previousAnimationLoopMode;
renderSession_.activeCameraIndex = previousActiveCameraIndex;
```

Archivo: `src/app/workspace/WorkspaceController.cpp`.

**Comprobación:** `test_workspace_models.cpp` selecciona la cámara de
`KeyframeCamera.gltf`, desactiva el bucle y verifica ambos ajustes tras
actualizar el shader y modificar un uniform.

## 5. Los modelos desplazados no se centraban en la vista

**Síntoma:** un modelo cuyo AABB no estaba centrado en el origen podía quedar
fuera de la vista, aunque se calculara correctamente su tamaño.

**Causa:** se usaba el radio del AABB para ajustar la distancia, pero la cámara
siempre apuntaba al origen. `Reset View` también restauraba ese origen.

**Solución:** almacenar el centro de la escena junto a su escala. Al importar
o volver a seleccionar un modelo se pasa su centro AABB; al restablecer la
vista se vuelve a ese centro. Las primitivas conservan el origen como centro.

Archivos: `src/app/workspace/PreviewInteractionState.cpp`,
`src/app/workspace/WorkspaceController.cpp` y
`src/rendering/opengl/PreviewRenderer.h`.

```cpp
void PreviewInteractionState::reset() {
    orbitAngles = glm::vec2(0.0F);
    panOffset = sceneCenter;
    cameraDistance = 4.0F * sceneScale;
}
```

```cpp
renderSession_.interactionState.setSceneScale(
    boundingRadius > 0.0F ? boundingRadius : 1.0F, boundsCenter);
```

**Comprobación:** `test_workspace_models.cpp` usa `KeyframeCube.gltf`, cuyo
centro no es el origen, y comprueba la carga, `Reset View`, el cambio a una
primitiva y la selección posterior del modelo.

## 6. El atajo `Ctrl+S` anunciado no guardaba

**Síntoma:** el menú mostraba `Ctrl+S`, pero pulsarlo no ejecutaba el guardado.

**Causa:** el texto del atajo en `ImGui::MenuItem` es informativo; faltaba
detectar la pulsación y enviarla al controlador.

**Solución:** detectar la combinación en `Application::drawUi` y reutilizar el
flujo de guardado y diagnóstico existente.

```cpp
if (ImGui::IsKeyDown(ImGuiMod_Ctrl) && ImGui::IsKeyPressed(ImGuiKey_S, false)) {
    workspace_.handleKeyChord("Ctrl+S");
}
```

```cpp
if (chord == "Ctrl+S") {
    return saveShaders();
}
```

**Comprobación:** `test_workspace_models.cpp` verifica que el atajo ejecuta el
guardado y muestra un error si el documento no tiene ruta.

## 7. Uniforms comentados o repetidos aparecían en el panel

**Síntoma:** el panel podía mostrar uniforms procedentes de comentarios o
duplicar uno declarado tanto en el vertex como en el fragment shader.

**Causa:** la búsqueda se hacía sobre todos los tokens de texto, incluidos
comentarios, y añadía cada declaración sin comprobar si ya existía.

**Solución:** retirar los comentarios de línea y bloque antes de buscar
declaraciones y conservar una única entrada por nombre.

Archivo: `src/rendering/shaders/UniformIntrospectionService.cpp`.

```cpp
std::istringstream input(withoutComments(source));
// ...
if (std::any_of(uniforms.begin(), uniforms.end(), [&name](const UniformDefinition& existing) {
        return existing.name == name;
    })) {
    continue;
}
```

**Comprobación:** `test_uniform_introspection.cpp` incluye comentarios de
ambos tipos y una declaración compartida entre etapas.

## Compilación y pruebas

Los ejecutables de las configuraciones Debug y Release se generan en
`build/Debug` y `build/Release`, respectivamente. Las pruebas OpenGL se
habilitan mediante `SHADEREDITOR_TEST_OPENGL=1`; requieren un contexto
OpenGL 4.6 y comprueban el resultado mediante lectura de píxeles.

El build final de `build` se ha compilado en ambas configuraciones. Las pruebas
de Debug y Release han pasado con `SHADEREDITOR_TEST_OPENGL=1`, incluida la
renderización de Fox y la comprobación de varias unidades de textura.
