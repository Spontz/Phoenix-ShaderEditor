#pragma once

#include <glad/glad.h>

#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace shadereditor {
// glGetUniformLocation is a string lookup inside the driver. A scene with many meshes would repeat
// thousands of those lookups per frame, so the result is cached per program.
class UniformLocationCache {
  public:
    [[nodiscard]] GLint location(GLuint program, std::string_view name) {
        auto& locations = programs_[program];
        const auto found = locations.find(name);
        if (found != locations.end()) {
            return found->second;
        }
        std::string key(name);
        const GLint location = glGetUniformLocation(program, key.c_str());
        locations.emplace(std::move(key), location);
        return location;
    }

    // Must be called before a program is deleted: OpenGL may reuse its name for a new program.
    void forget(GLuint program) { programs_.erase(program); }
    void clear() { programs_.clear(); }

  private:
    struct StringHash {
        using is_transparent = void;
        std::size_t operator()(std::string_view value) const { return std::hash<std::string_view> {}(value); }
    };
    using LocationMap = std::unordered_map<std::string, GLint, StringHash, std::equal_to<>>;
    std::unordered_map<GLuint, LocationMap> programs_;
};
}  // namespace shadereditor
