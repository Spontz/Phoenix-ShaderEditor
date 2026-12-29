#include "catch2/catch_test_macros.hpp"

#include "app/workspace/PreviewInteractionState.h"
#include "rendering/opengl/PreviewCamera.h"

#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>

#include <cmath>

namespace {
// Position of a world point on screen (x right, y up) as the free camera sees it.
glm::vec3 seen(const shadereditor::PreviewInteractionState& state, const glm::vec3& point) {
    return glm::vec3(shadereditor::PreviewCamera {}.view(state) * glm::vec4(point, 1.0F));
}
}

TEST_CASE("preview interaction state accumulates pan") {
    shadereditor::PreviewInteractionState state;
    state.pan({1.0F, 2.0F});

    REQUIRE(state.panOffset.x == -1.0F);
    REQUIRE(state.panOffset.y == 2.0F);
}

TEST_CASE("orbit moves the free camera and never the model matrix") {
    shadereditor::PreviewInteractionState state;
    shadereditor::PreviewCamera camera;

    const glm::vec3 initialPosition = camera.position(state);
    state.orbit({1.0F, 0.5F});

    // Orbiting must move the eye...
    REQUIRE(camera.position(state) != initialPosition);
    REQUIRE(std::abs(glm::length(camera.position(state)) - state.cameraDistance) < 1e-4F);

    // ...and must leave object placement untouched, otherwise the rotation would still be visible
    // after switching to a scene camera.
    const glm::mat4 model = camera.modelMatrix(state);
    REQUIRE(model == glm::mat4(1.0F));
}

TEST_CASE("panning moves the camera without displacing the model matrix") {
    shadereditor::PreviewInteractionState state;
    shadereditor::PreviewCamera camera;

    state.pan({1.0F, 2.0F});

    REQUIRE(camera.position(state).x == state.panOffset.x);
    REQUIRE(camera.position(state).y == state.panOffset.y);
    REQUIRE(camera.modelMatrix(state) == glm::mat4(1.0F));
}

TEST_CASE("dragging tilts and pans towards the screen from any orbit angle") {
    // Front, sides, behind, above the pole and upside down.
    const glm::vec2 angles[] = {{0.0F, 0.0F}, {1.57F, 0.0F}, {3.14F, 0.0F}, {-2.2F, 0.6F}, {0.8F, 2.5F}, {3.0F, -2.8F}};
    for (const auto& start : angles) {
        shadereditor::PreviewInteractionState state;
        state.orbitAngles = start;
        // A point of the object facing the camera.
        const glm::vec3 front = state.orientation() * glm::vec3(0.0F, 0.0F, 1.0F);
        const glm::vec3 before = seen(state, front);

        auto dragged = state;
        dragged.orbit({0.0F, 0.1F});  // mouse down
        REQUIRE(seen(dragged, front).y < before.y - 0.05F);

        dragged = state;
        dragged.orbit({0.1F, 0.0F});  // mouse right
        REQUIRE(seen(dragged, front).x > before.x);

        dragged = state;
        dragged.pan({0.5F, 0.0F});  // the scene follows the cursor
        REQUIRE(std::abs(seen(dragged, front).x - before.x - 0.5F) < 1e-4F);
        dragged = state;
        dragged.pan({0.0F, 0.5F});
        REQUIRE(std::abs(seen(dragged, front).y - before.y + 0.5F) < 1e-4F);

        // Turntable: the camera never rolls.
        REQUIRE(std::abs((state.orientation() * glm::vec3(1.0F, 0.0F, 0.0F)).y) < 1e-5F);
    }
}

TEST_CASE("gizmo axes view the target from the chosen world direction") {
    const glm::vec3 axes[] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (const auto& axis : axes) {
        shadereditor::PreviewInteractionState state;
        state.orbit({0.7F, 0.4F});
        state.lookFrom(axis);
        const shadereditor::PreviewCamera camera;
        REQUIRE(glm::distance(camera.position(state), axis * state.cameraDistance) < 1e-4F);
        // The top and bottom views still orbit horizontally in the cursor direction.
        const glm::vec3 front = state.orientation() * glm::vec3(0.0F, 0.0F, 1.0F);
        const float before = seen(state, front).x;
        state.orbit({0.1F, 0.1F});
        REQUIRE(seen(state, front).x >= before - 1e-4F);
    }
}

TEST_CASE("fly mode looks around and walks like a first person camera") {
    shadereditor::PreviewInteractionState state;
    const shadereditor::PreviewCamera camera;
    const auto forward = [&] { return glm::normalize(state.orientation() * glm::vec3(0.0F, 0.0F, -1.0F)); };

    // Looking turns around the eye: mouse right looks right, mouse down looks down.
    const glm::vec3 eye = state.eye();
    state.look({0.3F, 0.2F});
    REQUIRE(glm::distance(state.eye(), eye) < 1e-4F);
    REQUIRE(forward().x > 0.0F);
    REQUIRE(forward().y < 0.0F);
    state.look({0.0F, 10.0F});
    REQUIRE(forward().y < -0.99F);  // stops at straight down, never upside down
    REQUIRE((state.orientation() * glm::vec3(0.0F, 1.0F, 0.0F)).y > 0.0F);

    // W follows the view, E goes up in the world, D strafes to the screen's right.
    state.reset();
    state.look({1.0F, 0.0F});
    glm::vec3 start = state.eye();
    state.walk({0.0F, 0.0F, 1.0F}, 1.0F);
    REQUIRE(glm::distance(state.eye() - start, forward() * 0.15F) < 1e-4F);
    start = state.eye();
    state.walk({0.0F, 1.0F, 0.0F}, 1.0F);
    REQUIRE(glm::distance(state.eye() - start, glm::vec3(0.0F, 0.15F, 0.0F)) < 1e-4F);
    start = state.eye();
    state.walk({1.0F, 0.0F, 0.0F}, 1.0F);
    REQUIRE(seen(state, start).x < -0.1F);  // the old position is now to the left
    state.changeFlySpeed(1.0F);
    start = state.eye();
    state.walk({0.0F, 0.0F, 1.0F}, 1.0F);
    REQUIRE(std::abs(glm::distance(state.eye(), start) - 0.1875F) < 1e-4F);

    // Another camera's view is taken over, and moving the pivot does not change the picture.
    const glm::mat4 other = glm::lookAt(glm::vec3(3.0F, 1.0F, -2.0F), glm::vec3(0.0F, 0.5F, 0.0F), glm::vec3(0, 1, 0));
    state.placeCamera(other);
    for (const float distance : {0.2F, 3.0F}) {
        state.setPivotDistance(distance);
        const glm::mat4 view = camera.view(state);
        for (int column = 0; column < 4; ++column) {
            REQUIRE(glm::distance(view[column], other[column]) < 1e-4F);
        }
    }

    // Zooming close to a nearby pivot must not jump back out to the orbit framing minimum.
    state.setPivotDistance(0.2F);
    state.zoom(1.0F);
    REQUIRE(state.cameraDistance < 0.2F);
    state.zoom(-1.0F);
    REQUIRE(std::abs(state.cameraDistance - 0.2F) < 1e-4F);
}

TEST_CASE("the near plane only shrinks inside the scene bounds") {
    shadereditor::PreviewInteractionState state;
    state.setSceneScale(200.0F);
    const shadereditor::PreviewCamera camera;
    const auto nearPlane = [&] {
        const glm::mat4 projection = camera.projection(state, 1.0F);
        return projection[3][2] / (projection[2][2] - 1.0F);
    };
    REQUIRE(std::abs(nearPlane() - 10.0F) < 0.01F);  // orbit framing is unchanged
    state.setPivotDistance(1.0F);
    state.panOffset = state.sceneCenter;
    REQUIRE(std::abs(nearPlane() - 0.2F) < 0.01F);   // walls close by are not clipped
}

TEST_CASE("setSceneScale rescales default distance, zoom clamp and pan sensitivity") {
    shadereditor::PreviewInteractionState state;

    // A large imported model (bounding radius 50) should get a proportionally larger default
    // camera distance and zoom range than the ~1-unit built-in primitives.
    state.setSceneScale(50.0F);
    REQUIRE(state.cameraDistance == 4.0F * 50.0F);
    REQUIRE(state.orbitAngles == glm::vec2(0.0F));
    REQUIRE(state.panOffset == glm::vec3(0.0F));

    // Zooming all the way out should not exceed the scaled clamp.
    state.zoom(-1000.0F);
    REQUIRE(state.cameraDistance <= 12.0F * 50.0F);
    // Zooming all the way in should not go below the scaled clamp.
    state.zoom(1000.0F);
    REQUIRE(state.cameraDistance >= 1.25F * 50.0F);

    // Pan sensitivity scales with sceneScale so a fixed drag delta moves a large model further.
    state.panOffset = glm::vec3(0.0F);
    state.pan({1.0F, 0.0F});
    REQUIRE(state.panOffset.x == -1.0F * 50.0F);

    // Switching back to a primitive (sceneScale 1.0) restores the original defaults.
    state.setSceneScale(1.0F);
    REQUIRE(state.cameraDistance == 4.0F);

    // A non-positive/degenerate scale (e.g. a model that failed to produce a bounding radius)
    // should not leave the camera distance at zero.
    state.setSceneScale(0.0F);
    REQUIRE(state.sceneScale == 1.0F);
    REQUIRE(state.cameraDistance == 4.0F);
}
