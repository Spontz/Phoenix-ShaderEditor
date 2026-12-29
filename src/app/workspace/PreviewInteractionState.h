#pragma once

#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace shadereditor {
// Stores the camera gestures currently applied to the preview scene.
struct PreviewInteractionState {
    glm::vec2 orbitAngles {0.0F, 0.0F};
    glm::vec3 panOffset {0.0F, 0.0F, 0.0F};
    glm::vec3 sceneCenter {0.0F, 0.0F, 0.0F};
    float cameraDistance {4.0F};

    // Scale factor derived from the active model's bounding size (built-in primitives use the
    // default 1.0, since they are already ~1 unit across). Pan sensitivity and the zoom distance
    // clamp range are multiplied by this so that large/small imported models can still be
    // orbited, panned and zoomed comfortably instead of being stuck with primitive-tuned values.
    float sceneScale {1.0F};
    // Fly mode speed multiplier.
    float flySpeed {1.0F};

    // World rotation of the free camera built from orbitAngles (x = yaw, y = pitch).
    [[nodiscard]] glm::quat orientation() const;
    // World position of the free camera.
    [[nodiscard]] glm::vec3 eye() const;

    // Left-drag rotates the preview.
    void orbit(const glm::vec2& delta);
    // Views the target from the given world direction (e.g. +Y for a top view).
    void lookFrom(const glm::vec3& direction);

    // --- Fly mode: first person navigation of the same free camera ---
    // Turns the view around the eye (x = right, y = down, in radians).
    void look(const glm::vec2& delta);
    // Moves along the view: input x = strafe right, y = world up, z = forward.
    void walk(const glm::vec3& input, float seconds);
    // Keeps the view direction but removes an upside-down orientation and clamps the pitch.
    void levelOut();
    // Takes over the position and direction of another camera (e.g. a scene camera).
    void placeCamera(const glm::mat4& view);
    // Moves the orbit pivot along the view without changing what is seen.
    void setPivotDistance(float distance);
    // Wheel adjustment of the fly speed (1 = default for the scene size).
    void changeFlySpeed(float wheelDelta);
    // Right-drag shifts the framing without changing orbit; magnitude scales with sceneScale.
    void pan(const glm::vec2& delta);
    // Mouse-wheel zoom changes the camera distance while preserving the target; the min/max
    // distance clamp scales with sceneScale.
    void zoom(float wheelDelta);
    // Restores the default preview framing for the current sceneScale.
    void reset();
    // Sets a new sceneScale (e.g. after loading a model) and immediately reframes the camera
    // to a sensible default distance for that scale.
    void setSceneScale(float scale, const glm::vec3& center = glm::vec3(0.0F));
};
}  // namespace shadereditor
