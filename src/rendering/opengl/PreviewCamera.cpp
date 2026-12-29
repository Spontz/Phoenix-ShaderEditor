#include "rendering/opengl/PreviewCamera.h"

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec3.hpp>

#include <algorithm>

namespace shadereditor {
// Orbit moves the free camera around the target; it must never touch the model matrix, because
// objects have to stay at the transform authored in the file. Baking orbit into the model would
// also leak the free-camera framing into scene cameras, which share those object transforms.
glm::vec3 PreviewCamera::position(const PreviewInteractionState& interactionState) const {
    return interactionState.panOffset
         + interactionState.orientation() * glm::vec3(0.0F, 0.0F, interactionState.cameraDistance);
}

glm::mat4 PreviewCamera::modelMatrix(const PreviewInteractionState& interactionState) const {
    // Free-camera interaction never modifies object placement.
    (void)interactionState;
    return glm::mat4(1.0F);
}

glm::mat4 PreviewCamera::view(const PreviewInteractionState& interactionState) const {
    // Orbit swings the camera around the preview target; pan slides that target across the scene.
    const glm::vec3 target = interactionState.panOffset;
    const glm::vec3 eye = position(interactionState);
    // The camera's own up axis, so looking straight down or upside down stays well defined.
    const glm::vec3 up = interactionState.orientation() * glm::vec3(0.0F, 1.0F, 0.0F);
    return glm::lookAt(eye, target, up);
}

glm::mat4 PreviewCamera::projection(const PreviewInteractionState& interactionState, float aspectRatio) const {
    const float safeAspectRatio = aspectRatio > 0.0F ? aspectRatio : 1.0F;
    // Near/far clip planes scale with sceneScale so imported models much larger or smaller than
    // the ~1-unit built-in primitives are neither clipped nor z-fighting. Inside the scene bounds
    // (flying through a city, say) the near plane shrinks so nearby walls are not cut away.
    const float scale = interactionState.sceneScale;
    const float outside = glm::distance(position(interactionState), interactionState.sceneCenter) - scale;
    const float nearPlane = std::clamp(outside * 0.5F, 0.001F * scale, 0.05F * scale);
    const float farPlane = 200.0F * scale;
    return glm::perspective(glm::radians(45.0F), safeAspectRatio, nearPlane, farPlane);
}

glm::mat4 PreviewCamera::viewProjection(const PreviewInteractionState& interactionState, float aspectRatio) const {
    return projection(interactionState, aspectRatio) * view(interactionState) * modelMatrix(interactionState);
}
}  // namespace shadereditor
