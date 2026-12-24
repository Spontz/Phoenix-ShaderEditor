#include "catch2/catch_test_macros.hpp"

#include "services/files/ShaderFileService.h"
#include "rendering/models/AssimpModelLoader.h"
#include "rendering/shaders/UniformIntrospectionService.h"

#include <filesystem>

TEST_CASE("textured shader samples the bundled model's diffuse texture slot") {
    const auto root = std::filesystem::path(SHADEREDITOR_SOURCE_DIR);
    const auto shader = shadereditor::ShaderFileService {}.load(root / "assets" / "shaders" / "textured.glsl");
    const auto model = shadereditor::AssimpModelLoader {}.load(root / "assets" / "models" / "Fox" / "Fox.glb");
    REQUIRE(model.success);
    bool matchesSampler = false;
    for (const auto& uniform : shadereditor::UniformIntrospectionService {}.discover(shader)) {
        for (const auto& mesh : model.document.meshes) {
            for (const auto& slot : mesh.material.textureSlots) {
                if (uniform.kind == "sampler2D" && uniform.name == slot.shaderUniformName &&
                    !slot.embeddedImageData.empty()) {
                    matchesSampler = true;
                }
            }
        }
    }
    REQUIRE(matchesSampler);
}

TEST_CASE("example shaders can be loaded from assets") {
    shadereditor::ShaderFileService service;
    const auto root = std::filesystem::path(SHADEREDITOR_SOURCE_DIR);
    const auto shader = root / "assets" / "shaders" / "basic.glsl";

    const auto document = service.load(shader);

    REQUIRE(document.shaderPath.has_value());
    REQUIRE(document.shaderPath.value() == shader);
    REQUIRE(!document.vertexSource.empty());
    REQUIRE(!document.fragmentSource.empty());
}

// Spec 008: the mega shader and its two stylized siblings must parse the same way any other
// bundled shader does (#type vertex/#type fragment split by ShaderFileService).
TEST_CASE("mega material shader can be loaded from assets") {
    shadereditor::ShaderFileService service;
    const auto root = std::filesystem::path(SHADEREDITOR_SOURCE_DIR);
    const auto shader = root / "assets" / "shaders" / "mega_material.glsl";

    const auto document = service.load(shader);

    REQUIRE(document.shaderPath.has_value());
    REQUIRE(document.shaderPath.value() == shader);
    REQUIRE(!document.vertexSource.empty());
    REQUIRE(!document.fragmentSource.empty());
}

TEST_CASE("toon material shader can be loaded from assets") {
    shadereditor::ShaderFileService service;
    const auto root = std::filesystem::path(SHADEREDITOR_SOURCE_DIR);
    const auto shader = root / "assets" / "shaders" / "toon_material.glsl";

    const auto document = service.load(shader);

    REQUIRE(document.shaderPath.has_value());
    REQUIRE(document.shaderPath.value() == shader);
    REQUIRE(!document.vertexSource.empty());
    REQUIRE(!document.fragmentSource.empty());
}

TEST_CASE("rim lighting material shader can be loaded from assets") {
    shadereditor::ShaderFileService service;
    const auto root = std::filesystem::path(SHADEREDITOR_SOURCE_DIR);
    const auto shader = root / "assets" / "shaders" / "rim_lighting_material.glsl";

    const auto document = service.load(shader);

    REQUIRE(document.shaderPath.has_value());
    REQUIRE(document.shaderPath.value() == shader);
    REQUIRE(!document.vertexSource.empty());
    REQUIRE(!document.fragmentSource.empty());
}
