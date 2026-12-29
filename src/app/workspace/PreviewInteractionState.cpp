#include "app/workspace/PreviewInteractionState.h"

#include <glm/geometric.hpp>
#include <glm/matrix.hpp>

#include <algorithm>
#include <cmath>

namespace shadereditor {
namespace {
constexpr float kPi = 3.14159265359F;
constexpr float kTwoPi = 2.0F * kPi;
constexpr float kMaxFlyPitch = 1.55F;    // just short of straight up/down
constexpr float kFlyUnitsPerScale = 0.15F;  // scene radii per second at speed 1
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
    // Orbit zoom stops before entering the model. Closer than that (after flying), the
    // multiplicative step keeps approaching the pivot without ever jumping back out.
    const float framingMinimum = 1.25F * sceneScale;
    const float minimum = cameraDistance >= framingMinimum ? framingMinimum : 0.001F * sceneScale;
    cameraDistance = std::clamp(cameraDistance * std::exp(-wheelDelta * 0.15F), minimum, 12.0F * sceneScale);
}

glm::vec3 PreviewInteractionState::eye() const {
    return panOffset + orientation() * glm::vec3(0.0F, 0.0F, cameraDistance);
}

void PreviewInteractionState::look(const glm::vec2& delta) {
    const glm::vec3 position = eye();
    orbitAngles.x = std::remainder(orbitAngles.x + delta.x, kTwoPi);
    orbitAngles.y = std::clamp(orbitAngles.y + delta.y, -kMaxFlyPitch, kMaxFlyPitch);
    panOffset = position - orientation() * glm::vec3(0.0F, 0.0F, cameraDistance);
}

void PreviewInteractionState::walk(const glm::vec3& input, float seconds) {
    const glm::vec3 direction = orientation() * glm::vec3(input.x, 0.0F, -input.z) + glm::vec3(0.0F, input.y, 0.0F);
    if (glm::dot(direction, direction) < 1e-6F) {
        return;
    }
    panOffset += glm::normalize(direction) * (flySpeed * kFlyUnitsPerScale * sceneScale * seconds);
}

void PreviewInteractionState::levelOut() {
    const glm::vec3 position = eye();
    if (std::cos(orbitAngles.y) < -0.001F) {  // upside down: the same direction seen upright
        orbitAngles.x = std::remainder(orbitAngles.x + kPi, kTwoPi);
        orbitAngles.y = std::remainder(kPi - orbitAngles.y, kTwoPi);
    }
    orbitAngles.y = std::clamp(orbitAngles.y, -kMaxFlyPitch, kMaxFlyPitch);
    panOffset = position - orientation() * glm::vec3(0.0F, 0.0F, cameraDistance);
}

void PreviewInteractionState::placeCamera(const glm::mat4& view) {
    const glm::mat4 world = glm::inverse(view);
    const glm::vec3 position(world[3]);
    const glm::vec3 forward = -glm::normalize(glm::vec3(world[2]));
    lookFrom(-forward);
    panOffset = position + forward * cameraDistance;
    levelOut();
}

void PreviewInteractionState::setPivotDistance(float distance) {
    const glm::vec3 position = eye();
    cameraDistance = std::max(distance, 0.001F * sceneScale);
    panOffset = position - orientation() * glm::vec3(0.0F, 0.0F, cameraDistance);
}

void PreviewInteractionState::changeFlySpeed(float wheelDelta) {
    flySpeed = std::clamp(flySpeed * std::pow(1.25F, wheelDelta), 0.05F, 20.0F);
}

void PreviewInteractionState::reset() {
    orbitAngles = glm::vec2(0.0F);
    panOffset = sceneCenter;
    cameraDistance = 4.0F * sceneScale;
    flySpeed = 1.0F;
}

void PreviewInteractionState::setSceneScale(float scale, const glm::vec3& center) {
    // Guard against degenerate models (e.g. a single point, or a load that produced no vertices)
    // collapsing the camera distance to zero, which would make the preview unusable.
    sceneScale = scale > 0.0001F ? scale : 1.0F;
    sceneCenter = center;
    reset();
}
}  // namespace shadereditor
