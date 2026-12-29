#include "catch2/catch_test_macros.hpp"

#include "editor/ShaderPairDocument.h"
#include "rendering/shaders/UniformIntrospectionService.h"

TEST_CASE("uniform introspection ignores comments and deduplicates shared uniforms") {
    shadereditor::ShaderPairDocument document;
    document.vertexSource =
        "// uniform float commentedLine;\n"
        "/* uniform vec3 commentedBlock;\n uniform float alsoCommented; */\n"
        "uniform float shared; uniform vec2 vertexOnly;";
    document.fragmentSource = "uniform float shared; uniform vec4 fragmentOnly;";
    const auto uniforms = shadereditor::UniformIntrospectionService {}.discover(document);
    REQUIRE(uniforms.size() == 3);
    REQUIRE(uniforms[0].name == "shared");
    REQUIRE(uniforms[1].name == "vertexOnly");
    REQUIRE(uniforms[2].name == "fragmentOnly");
}

TEST_CASE("uniform introspection detects vector and matrix uniforms") {
    shadereditor::ShaderPairDocument document;
    document.vertexSource = "uniform mat4 MVP; uniform vec3 uCameraPos; uniform vec2 u_offset; void main(){}";
    document.fragmentSource = "uniform vec3 u_tint; uniform mat3 u_basis; uniform mat2 u_uv; void main(){}";

    shadereditor::UniformIntrospectionService introspection;
    const auto uniforms = introspection.discover(document);

    REQUIRE(uniforms.size() == 4);
    REQUIRE(uniforms[0].kind == "vec2");
    REQUIRE(uniforms[1].kind == "vec3");
}

TEST_CASE("uniform introspection preserves literal shader initializers") {
    shadereditor::ShaderPairDocument document;
    document.fragmentSource =
        "uniform float spacing = 8.0; uniform float tint = 0.0; "
        "uniform vec3 paper = vec3(1.0, 0.88, 0.74); "
        "uniform vec3 light = vec3(1.0); uniform bool enabled = true; "
        "uniform int layers = 4; uniform vec2 offset = vec2(-1.0, 2.0); "
        "uniform vec4 color = vec4(0.2, 0.3, 0.4, 1.0);";
    const auto uniforms = shadereditor::UniformIntrospectionService {}.discover(document);
    REQUIRE(uniforms.size() == 8);
    REQUIRE(std::get<float>(uniforms[0].currentValue) == 8.0F);
    REQUIRE(std::get<float>(uniforms[1].currentValue) == 0.0F);
    REQUIRE(std::get<glm::vec3>(uniforms[2].currentValue) == glm::vec3(1.0F, 0.88F, 0.74F));
    REQUIRE(std::get<glm::vec3>(uniforms[3].currentValue) == glm::vec3(1.0F));
    REQUIRE(std::get<bool>(uniforms[4].currentValue));
    REQUIRE(std::get<int>(uniforms[5].currentValue) == 4);
    REQUIRE(std::get<glm::vec2>(uniforms[6].currentValue) == glm::vec2(-1.0F, 2.0F));
    REQUIRE(std::get<glm::vec4>(uniforms[7].currentValue) == glm::vec4(0.2F, 0.3F, 0.4F, 1.0F));
    REQUIRE(uniforms[2].defaultValue == uniforms[2].currentValue);
}

TEST_CASE("unsupported initializers do not interrupt discovery of later uniforms") {
    shadereditor::ShaderPairDocument document;
    document.fragmentSource =
        "uniform float expression = 1.0 / 2.0; "
        "uniform vec3 constructed = vec3(vec2(1.0), 0.5); "
        "uniform float spacing = 8.0;";
    const auto uniforms = shadereditor::UniformIntrospectionService {}.discover(document);
    REQUIRE(uniforms.size() == 3);
    REQUIRE(std::get<float>(uniforms.back().currentValue) == 8.0F);
}

TEST_CASE("uniform introspection recognizes Phoenix auto-uniforms as read-only") {
    shadereditor::ShaderPairDocument document;
    // Playback, viewport, material, and skeletal-animation values are supplied by the app/engine,
    // never the user.
    document.fragmentSource =
        "uniform float t; uniform float tend; uniform float beat; "
        "uniform float vpWidth; uniform float vpHeight; uniform float aspectRatio; "
        "uniform vec3 Mat_Ka; uniform vec3 Mat_Kd; uniform vec3 Mat_Ks; "
        "uniform float Mat_KsStrenght; uniform mat4 gBones[100]; "
        "uniform float u_userValue; void main(){}";

    shadereditor::UniformIntrospectionService introspection;
    const auto uniforms = introspection.discover(document);

    REQUIRE(uniforms.size() == 12);
    for (const auto& uniform : uniforms) {
        if (uniform.name == "u_userValue") {
            REQUIRE(uniform.provenance == shadereditor::UniformProvenance::User);
            REQUIRE(uniform.editable);
            continue;
        }
        // "gBones" must have its "[100]" array suffix stripped so it can be matched by name.
        REQUIRE(uniform.name.find('[') == std::string::npos);
        REQUIRE(uniform.provenance == shadereditor::UniformProvenance::PhoenixAuto);
        REQUIRE(!uniform.editable);
    }
}

// Spec 008: model_mega_material.glsl's hasPbrWorkflow/hasSpecularMap/hasHeightMap are supplied
// per-mesh by PreviewRenderer::bindMeshMaterial every frame, exactly like hasPbrTextures/
// hasNormalMap; they must be recognized as read-only auto-uniforms too, or the Uniforms panel
// would render unresponsive sliders for them (same bug class as the other material flags above).
TEST_CASE("uniform introspection recognizes mega shader material flags as read-only") {
    shadereditor::ShaderPairDocument document;
    document.fragmentSource =
        "uniform bool hasPbrWorkflow; uniform bool hasSpecularMap; uniform bool hasHeightMap; "
        "void main(){}";

    shadereditor::UniformIntrospectionService introspection;
    const auto uniforms = introspection.discover(document);

    REQUIRE(uniforms.size() == 3);
    for (const auto& uniform : uniforms) {
        REQUIRE(uniform.provenance == shadereditor::UniformProvenance::PhoenixAuto);
        REQUIRE(!uniform.editable);
    }
}

TEST_CASE("viewport Phoenix auto-uniforms require scalar float declarations") {
    shadereditor::ShaderPairDocument document;
    document.fragmentSource =
        "uniform vec2 vpWidth; "
        "uniform int vpHeight; "
        "uniform float aspectRatio; "
        "void main(){}";

    shadereditor::UniformIntrospectionService introspection;
    const auto uniforms = introspection.discover(document);

    REQUIRE(uniforms.size() == 3);
    REQUIRE(uniforms[0].name == "vpWidth");
    REQUIRE(uniforms[0].provenance == shadereditor::UniformProvenance::User);
    REQUIRE(uniforms[0].editable);
    REQUIRE(uniforms[1].name == "vpHeight");
    REQUIRE(uniforms[1].provenance == shadereditor::UniformProvenance::User);
    REQUIRE(uniforms[1].editable);
    REQUIRE(uniforms[2].name == "aspectRatio");
    REQUIRE(uniforms[2].provenance == shadereditor::UniformProvenance::PhoenixAuto);
    REQUIRE(!uniforms[2].editable);
}

TEST_CASE("uniform introspection excludes engine-owned MVP/uCameraPos/model uniforms entirely") {
    shadereditor::ShaderPairDocument document;
    // "model" (per-frame orbit rotation matrix) is engine-owned exactly like MVP/uCameraPos: it
    // must never be surfaced to the Uniforms panel at all (not even as a read-only row), since
    // the user has no meaningful value to inspect or edit for it.
    document.vertexSource = "uniform mat4 MVP; uniform vec3 uCameraPos; uniform mat4 model; uniform vec2 u_offset; void main(){}";

    shadereditor::UniformIntrospectionService introspection;
    const auto uniforms = introspection.discover(document);

    REQUIRE(uniforms.size() == 1);
    REQUIRE(uniforms.front().name == "u_offset");
}

TEST_CASE("engine-managed matrices are never surfaced as editable uniforms") {
    shadereditor::ShaderPairDocument document;
    // Phoenix supplies view/projection/MVP/model/uCameraPos itself, so they must never reach the
    // Uniforms panel even though they are declared in the shader (FR-027).
    document.vertexSource =
        "uniform mat4 view; uniform mat4 projection; uniform mat4 MVP; uniform mat4 model; "
        "uniform vec3 uCameraPos; uniform float u_custom; void main(){}";

    shadereditor::UniformIntrospectionService introspection;
    const auto uniforms = introspection.discover(document);

    REQUIRE(uniforms.size() == 1);
    REQUIRE(uniforms.front().name == "u_custom");
}
