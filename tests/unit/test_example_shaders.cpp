#include "catch2/catch_test_macros.hpp"

#include "services/files/ShaderFileService.h"
#include "rendering/models/AssimpModelLoader.h"
#include "rendering/shaders/UniformIntrospectionService.h"

#include <filesystem>

TEST_CASE("textured shader samples the bundled model's diffuse texture slot") {
    const auto root = std::filesystem::path(SHADEREDITOR_SOURCE_DIR);
    const auto shader = shadereditor::ShaderFileService {}.load(root / "assets" / "shaders" / "model_textured.glsl");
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
    const auto shader = root / "assets" / "shaders" / "model_basic.glsl";

    const auto document = service.load(shader);

    REQUIRE(document.shaderPath.has_value());
    REQUIRE(document.shaderPath.value() == shader);
    REQUIRE(!document.vertexSource.empty());
    REQUIRE(!document.fragmentSource.empty());
}

TEST_CASE("bundled model and post-processing shaders have distinct names and load both stages") {
    shadereditor::ShaderFileService service;
    const auto directory = std::filesystem::path(SHADEREDITOR_SOURCE_DIR) / "assets" / "shaders";
    bool foundModel = false;
    bool foundPost = false;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(directory)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".glsl") {
            continue;
        }
        const auto relative = std::filesystem::relative(entry.path(), directory);
        const bool post = *relative.begin() == "post";
        REQUIRE(entry.path().filename().string().starts_with(post ? "post_" : "model_"));
        const auto document = service.load(entry.path());
        REQUIRE(document.shaderPath == entry.path());
        REQUIRE(!document.vertexSource.empty());
        REQUIRE(!document.fragmentSource.empty());
        foundPost |= post;
        foundModel |= !post;
    }
    REQUIRE(foundModel);
    REQUIRE(foundPost);
}

// Spec 008: the mega shader and its two stylized siblings must parse the same way any other
// bundled shader does (#type vertex/#type fragment split by ShaderFileService).
TEST_CASE("mega material shader can be loaded from assets") {
    shadereditor::ShaderFileService service;
    const auto root = std::filesystem::path(SHADEREDITOR_SOURCE_DIR);
    const auto shader = root / "assets" / "shaders" / "model_mega_material.glsl";

    const auto document = service.load(shader);

    REQUIRE(document.shaderPath.has_value());
    REQUIRE(document.shaderPath.value() == shader);
    REQUIRE(!document.vertexSource.empty());
    REQUIRE(!document.fragmentSource.empty());
}

TEST_CASE("toon material shader can be loaded from assets") {
    shadereditor::ShaderFileService service;
    const auto root = std::filesystem::path(SHADEREDITOR_SOURCE_DIR);
    const auto shader = root / "assets" / "shaders" / "model_toon_material.glsl";

    const auto document = service.load(shader);

    REQUIRE(document.shaderPath.has_value());
    REQUIRE(document.shaderPath.value() == shader);
    REQUIRE(!document.vertexSource.empty());
    REQUIRE(!document.fragmentSource.empty());
}

TEST_CASE("rim lighting material shader can be loaded from assets") {
    shadereditor::ShaderFileService service;
    const auto root = std::filesystem::path(SHADEREDITOR_SOURCE_DIR);
    const auto shader = root / "assets" / "shaders" / "model_rim_lighting_material.glsl";

    const auto document = service.load(shader);

    REQUIRE(document.shaderPath.has_value());
    REQUIRE(document.shaderPath.value() == shader);
    REQUIRE(!document.vertexSource.empty());
    REQUIRE(!document.fragmentSource.empty());
}
