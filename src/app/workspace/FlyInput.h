#pragma once

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace shadereditor {
// One frame of first person navigation input, independent of the windowing system.
struct FlyInput {
    glm::vec2 mouseDelta {0.0F, 0.0F};  // pixels, x right and y down
    glm::vec3 move {0.0F, 0.0F, 0.0F};  // x strafe right, y up, z forward (each -1..1)
    bool fast {false};
    float wheel {0.0F};                 // changes the speed
    bool togglePlayback {false};
    float seconds {0.0F};               // frame duration
};
}  // namespace shadereditor
