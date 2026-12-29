#include "app/workspace/PreviewInteractionState.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

namespace shadereditor {
namespace {
constexpr float kTwoPi = 6.28318530718F;
}

glm::quat PreviewInteractionState::orientation() const {
    // Yaw about the world up axis, then pitch about the camera's own right axis (Blender's
    // "turntable"): the horizon stays level and vertical drags always tilt towards the screen.
    return glm::angleAxis(-orbitAngles.x, glm::vec3(0.0F, 1.0F, 0.0F))
         * glm::angleAxis(-orbitAngles.y, glm::vec3(1.0F, 0.0F, 0.0F));
}

void PreviewInteractionState::orbit(const glm::vec2& delta) {
    // Upside down, the world up axis points down on screen, so yaw is mirrored to keep the scene
    // following the cursor. The tolerance keeps the exact top and bottom views "upright".
    const float yawDirection = std::cos(orbitAngles.y) < -0.001F ? -1.0F : 1.0F;
    orbitAngles.x = std::remainder(orbitAngles.x + delta.x * yawDirection, kTwoPi);
    orbitAngles.y = std::remainder(orbitAngles.y + delta.y, kTwoPi);
}

// Pan moves along the camera's right/up axes so the scene follows the cursor from any angle,
// scaled by sceneScale so large and small models move proportionally.
void PreviewInteractionState::pan(const glm::vec2& delta) {
    panOffset += orientation() * glm::vec3(-delta.x, delta.y, 0.0F) * sceneScale;
}

void PreviewInteractionState::lookFrom(const glm::vec3& direction) {
    const glm::vec3 axis = glm::normalize(direction);
    orbitAngles.y = std::asin(std::clamp(axis.y, -1.0F, 1.0F));
    // Yaw is undefined when looking straight down or up; use the front orientation.
    orbitAngles.x = std::abs(axis.y) > 0.999F ? 0.0F : std::atan2(-axis.x, axis.z);
}

void PreviewInteractionState::zoom(float wheelDelta) {
    cameraDistance = std::clamp(cameraDistance * std::exp(-wheelDelta * 0.15F), 1.25F * sceneScale, 12.0F * sceneScale);
}

void PreviewInteractionState::reset() {
    orbitAngles = glm::vec2(0.0F);
    panOffset = sceneCenter;
    cameraDistance = 4.0F * sceneScale;
}

void PreviewInteractionState::setSceneScale(float scale, const glm::vec3& center) {
    // Guard against degenerate models (e.g. a single point, or a load that produced no vertices)
    // collapsing the camera distance to zero, which would make the preview unusable.
    sceneScale = scale > 0.0001F ? scale : 1.0F;
    sceneCenter = center;
    reset();
}
}  // namespace shadereditor
