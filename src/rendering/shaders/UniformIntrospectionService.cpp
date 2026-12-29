#include "rendering/shaders/UniformIntrospectionService.h"

#include <glm/mat2x2.hpp>
#include <glm/mat3x3.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <cmath>
#include <optional>
#include <sstream>

namespace shadereditor {
namespace {
std::string withoutComments(const std::string& source) {
    std::string result;
    result.reserve(source.size());
    bool lineComment = false;
    bool blockComment = false;
    for (std::size_t i = 0; i < source.size(); ++i) {
        const char current = source[i];
        const char next = i + 1 < source.size() ? source[i + 1] : '\0';
        if (lineComment) {
            if (current == '\n') {
                lineComment = false;
                result += '\n';
            }
        } else if (blockComment) {
            if (current == '*' && next == '/') {
                blockComment = false;
                ++i;
            } else if (current == '\n') {
                result += '\n';
            }
        } else if (current == '/' && (next == '/' || next == '*')) {
            lineComment = next == '/';
            blockComment = next == '*';
            result += ' ';
            ++i;
        } else {
            result += current;
        }
    }
    return result;
}

// Phoenix engine auto-uniforms recognized by name: their value is supplied automatically by
// ShaderEditor (playback clock, active mesh material, bone animator) rather than by the user.
// Each entry pairs the exact Phoenix uniform name with the GLSL type it must declare to be
// treated as auto-populated; any other type for that name is left as an ordinary user uniform
// (see data-model.md's "Recognized auto-uniform table").
bool isPhoenixAutoUniform(const std::string& name, const std::string& type) {
    if ((name == "t" || name == "tend" || name == "beat") && type == "float") {
        return true;
    }
    if ((name == "vpWidth" || name == "vpHeight" || name == "aspectRatio") && type == "float") {
        return true;
    }
    if ((name == "Mat_Ka" || name == "Mat_Kd" || name == "Mat_Ks") && type == "vec3") {
        return true;
    }
    if (name == "Mat_KsStrenght" && type == "float") {
        return true;
    }
    // glTF metallic-roughness/transmission material properties (see AssimpModelLoader/
    // PreviewRenderer::bindMeshMaterial): these are supplied per-mesh from the imported
    // material's actual authored values, exactly like Mat_Ka/Mat_Kd/Mat_Ks above, so they must
    // be recognized here too - otherwise the Uniforms panel renders them as ordinary editable
    // sliders whose value bindMeshMaterial() silently overwrites every frame, making the sliders
    // appear completely unresponsive.
    if ((name == "metallicFactor" || name == "roughnessFactor" || name == "transmissionFactor" ||
         name == "materialOpacity") && type == "float") {
        return true;
    }
    if ((name == "hasPbrTextures" || name == "hasDiffuseTexture") && type == "bool") {
        return true;
    }
    // glTF normal/emissive material properties (see AssimpModelLoader/
    // PreviewRenderer::bindMeshMaterial): auto-supplied per-mesh exactly like the PBR fields
    // above.
    if ((name == "hasNormalMap" || name == "hasEmissiveTexture") && type == "bool") {
        return true;
    }
    if (name == "emissiveFactor" && type == "vec3") {
        return true;
    }
    // Spec 008 (model_mega_material.glsl): hasPbrWorkflow/hasSpecularMap/hasHeightMap are auto-supplied
    // per-mesh from the imported material's actual data (see AssimpModelLoader/
    // PreviewRenderer::bindMeshMaterial), exactly like hasPbrTextures/hasNormalMap above, so they
    // must be recognized here too to avoid the same "unresponsive slider" bug.
    if ((name == "hasPbrWorkflow" || name == "hasSpecularMap" || name == "hasHeightMap") && type == "bool") {
        return true;
    }
    // "gBones" is always an array (e.g. "uniform mat4 gBones[100];"); the simple tokenizer below
    // strips the "[...]" suffix from the name before this check runs, so only the type matters here.
    if (name == "gBones" && type == "mat4") {
        return true;
    }
    return false;
}

UniformDefinition makeUniformDefinition(const std::string& type, const std::string& name) {
    UniformDefinition uniform;
    uniform.name = name;
    uniform.kind = type;

    // Keep defaults useful for immediate preview feedback when the shader first loads.
    if (type == "bool") {
        uniform.componentCount = 1;
        uniform.defaultValue = UniformValue {false};
        uniform.currentValue = uniform.defaultValue;
        return uniform;
    }
    if (type == "int") {
        uniform.componentCount = 1;
        uniform.defaultValue = UniformValue {0};
        uniform.currentValue = uniform.defaultValue;
        return uniform;
    }
    if (type == "float") {
        uniform.componentCount = 1;
        uniform.defaultValue = UniformValue {0.5F};
        uniform.currentValue = uniform.defaultValue;
        return uniform;
    }
    if (type == "vec2") {
        uniform.componentCount = 2;
        uniform.defaultValue = UniformValue {glm::vec2(0.0F, 0.0F)};
        uniform.currentValue = uniform.defaultValue;
        return uniform;
    }
    if (type == "vec3") {
        uniform.componentCount = 3;
        uniform.defaultValue = UniformValue {glm::vec3(0.2F, 0.6F, 0.9F)};
        uniform.currentValue = uniform.defaultValue;
        return uniform;
    }
    if (type == "vec4") {
        uniform.componentCount = 4;
        uniform.defaultValue = UniformValue {glm::vec4(0.85F, 0.35F, 0.25F, 1.0F)};
        uniform.currentValue = uniform.defaultValue;
        return uniform;
    }
    if (type == "mat2") {
        uniform.componentCount = 4;
        uniform.defaultValue = UniformValue {glm::mat2(1.0F)};
        uniform.currentValue = uniform.defaultValue;
        return uniform;
    }
    if (type == "mat3") {
        uniform.componentCount = 9;
        uniform.defaultValue = UniformValue {glm::mat3(1.0F)};
        uniform.currentValue = uniform.defaultValue;
        return uniform;
    }
    if (type == "mat4") {
        uniform.componentCount = 16;
        uniform.defaultValue = UniformValue {glm::mat4(1.0F)};
        uniform.currentValue = uniform.defaultValue;
        return uniform;
    }
    if (type == "sampler2D") {
        uniform.componentCount = 1;
        uniform.defaultValue = UniformValue {std::string {}};
        uniform.currentValue = uniform.defaultValue;
        return uniform;
    }

    uniform.editable = false;
    uniform.componentCount = 1;
    uniform.defaultValue = UniformValue {0.0F};
    uniform.currentValue = uniform.defaultValue;
    return uniform;
}

std::optional<UniformValue> literalInitializer(const std::string& type, std::string initializer) {
    const auto equal = initializer.find('=');
    if (equal == std::string::npos) {
        return std::nullopt;
    }
    initializer.erase(0, equal + 1);
    std::istringstream scalar(initializer);
    if (type == "float") {
        float value {};
        if (scalar >> value && std::isfinite(value) && (scalar >> std::ws).eof()) return UniformValue {value};
    } else if (type == "int") {
        int value {};
        if (scalar >> value && (scalar >> std::ws).eof()) return UniformValue {value};
    } else if (type == "bool") {
        std::string value;
        if (scalar >> value && (scalar >> std::ws).eof()) {
            if (value == "true") return UniformValue {true};
            if (value == "false") return UniformValue {false};
        }
    } else if (type == "vec2" || type == "vec3" || type == "vec4") {
        std::string constructor;
        if (!std::getline(scalar >> std::ws, constructor, '(')) return std::nullopt;
        const auto last = constructor.find_last_not_of(" \t\r\n");
        if (last == std::string::npos) return std::nullopt;
        constructor.erase(last + 1);
        if (constructor != type) return std::nullopt;
        std::string components;
        if (!std::getline(scalar, components, ')') || !(scalar >> std::ws).eof()) return std::nullopt;
        std::vector<float> values;
        std::istringstream arguments(components);
        std::string argument;
        while (std::getline(arguments, argument, ',')) {
            std::istringstream number(argument);
            float value {};
            if (!(number >> value) || !std::isfinite(value) || !(number >> std::ws).eof()) return std::nullopt;
            values.push_back(value);
        }
        const std::size_t count = type == "vec2" ? 2 : (type == "vec3" ? 3 : 4);
        if (values.size() == 1) values.resize(count, values.front());
        if (values.size() != count) return std::nullopt;
        if (type == "vec2") return UniformValue {glm::vec2(values[0], values[1])};
        if (type == "vec3") return UniformValue {glm::vec3(values[0], values[1], values[2])};
        return UniformValue {glm::vec4(values[0], values[1], values[2], values[3])};
    }
    return std::nullopt;
}

void collectUniforms(const std::string& source, std::vector<UniformDefinition>& uniforms, bool postProcess) {
    std::istringstream input(withoutComments(source));
    std::string token;
    while (input >> token) {
        if (token == "uniform") {
            // The editor only needs simple token discovery for the current in-app preview workflow.
            std::string type;
            std::string name;
            input >> type >> name;
            std::string initializer;
            if (!name.empty() && name.back() == ';') {
                name.pop_back();
            } else {
                std::getline(input, initializer, ';');
            }
            // Strip an array suffix (e.g. "gBones[100]" -> "gBones") so array declarations like
            // Phoenix's "uniform mat4 gBones[100];" are matched by plain name/type comparisons.
            const auto bracketPosition = name.find('[');
            if (bracketPosition != std::string::npos) {
                name.erase(bracketPosition);
            }
            // Engine-managed matrices are uploaded every frame by PreviewRenderer from the active
            // camera, so they must never be discovered as user-editable uniforms (FR-012). Phoenix
            // declares "view"/"projection" the same way it declares "model"/"MVP".
            if (!postProcess && (name == "MVP" || name == "uCameraPos" || name == "model" || name == "view" || name == "projection")) {
                continue;
            }
            if (std::any_of(uniforms.begin(), uniforms.end(), [&name](const UniformDefinition& existing) {
                    return existing.name == name;
                })) {
                continue;
            }
            UniformDefinition uniform = makeUniformDefinition(type, name);
            uniform.isArray = bracketPosition != std::string::npos;
            if (const auto value = literalInitializer(type, initializer)) {
                uniform.defaultValue = *value;
                uniform.currentValue = *value;
            }
            if (!postProcess && isPhoenixAutoUniform(name, type)) {
                // Auto-uniforms are computed by the engine every frame, so the Uniforms panel
                // must never let the user edit them directly (FR-012).
                uniform.provenance = UniformProvenance::PhoenixAuto;
                uniform.editable = false;
            }
            uniforms.push_back(std::move(uniform));
        }
    }
}
}

std::vector<UniformDefinition> UniformIntrospectionService::discover(const ShaderPairDocument& document, bool postProcess) const {
    std::vector<UniformDefinition> uniforms;
    collectUniforms(document.vertexSource, uniforms, postProcess);
    collectUniforms(document.fragmentSource, uniforms, postProcess);
    return uniforms;
}
}  // namespace shadereditor
