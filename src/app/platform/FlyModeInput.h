#pragma once

#include "app/workspace/FlyInput.h"

struct GLFWwindow;

namespace shadereditor {
// Captures the mouse for fly mode and translates GLFW keyboard/mouse state into FlyInput. While
// captured, Dear ImGui ignores the mouse and keyboard, so typing or shortcuts cannot happen.
class FlyModeInput {
  public:
    void capture(GLFWwindow* window);
    void release(GLFWwindow* window);
    [[nodiscard]] bool active() const { return active_; }
    // Fills `input` for this frame. Returns false when the user asks to leave fly mode (Esc, F,
    // or the window losing focus).
    bool poll(GLFWwindow* window, float wheel, float seconds, FlyInput& input);

  private:
    bool active_ {false};
    double lastX_ {0.0};
    double lastY_ {0.0};
    // Previous key states, so holding a key triggers its action only once.
    bool escapeDown_ {false};
    bool exitKeyDown_ {false};
    bool playKeyDown_ {false};
};
}  // namespace shadereditor
