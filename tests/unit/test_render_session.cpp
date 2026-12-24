#include "catch2/catch_test_macros.hpp"

#include "editor/ShaderPairDocument.h"
#include "rendering/opengl/PreviewCamera.h"
#include "rendering/opengl/PreviewRenderer.h"
#include "rendering/models/AssimpModelLoader.h"
#include "rendering/shaders/UniformIntrospectionService.h"
#include "services/files/ShaderFileService.h"

#include <GLFW/glfw3.h>

#include <array>
#include <cmath>
#include <cstdlib>
#include <limits>

TEST_CASE("model material textures retain separate OpenGL texture units") {
    // This integration test requires a desktop OpenGL context; opt in on a graphics-capable host.
    const char* enabled = std::getenv("SHADEREDITOR_TEST_OPENGL");
    if (enabled == nullptr || std::string(enabled) != "1") {
        return;
    }

    REQUIRE(glfwInit() == GLFW_TRUE);
    struct ContextGuard {
        GLFWwindow* window {nullptr};
        ~ContextGuard() {
            if (window != nullptr) {
                glfwDestroyWindow(window);
            }
            glfwTerminate();
        }
    } context;
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    context.window = glfwCreateWindow(16, 16, "texture test", nullptr, nullptr);
    REQUIRE(context.window != nullptr);
    glfwMakeContextCurrent(context.window);
    REQUIRE(gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress)) != 0);

    {
        shadereditor::ShaderPairDocument shader;
        shader.vertexSource = "#version 330 core\nlayout(location=0) in vec3 p; void main(){gl_Position=vec4(p,1);}";
        shader.fragmentSource =
            "#version 330 core\nout vec4 color;\n"
            "uniform sampler2D texture_diffuse1;\n"
            "uniform sampler2D texture_normal1;\n"
            "uniform sampler2D manualTexture;\n"
            "void main(){color=vec4(texture(texture_diffuse1,vec2(0)).r,"
            "texture(texture_normal1,vec2(0)).g,texture(manualTexture,vec2(0)).b,1);}";
        const auto uniforms = shadereditor::UniformIntrospectionService {}.discover(shader);
        shadereditor::PreviewRenderer renderer;
        auto session = renderer.updatePreview(shader, "plane", uniforms);
        REQUIRE(session.programStatus == shadereditor::ProgramStatus::Linked);

        // A 1x1 24-bit BMP with a four-byte padded row, decoded by stb_image.
        const auto bitmap = [](unsigned char red, unsigned char green, unsigned char blue) {
            std::vector<unsigned char> data(58, 0);
            data[0] = 'B'; data[1] = 'M'; data[2] = 58; data[10] = 54;
            data[14] = 40; data[18] = 1; data[22] = 1; data[26] = 1; data[28] = 24;
            data[54] = blue; data[55] = green; data[56] = red;
            return data;
        };
        shadereditor::ModelDocument model;
        shadereditor::ModelMesh mesh;
        mesh.vertices.resize(3);
        mesh.vertices[0].position = {-1.0F, -1.0F, 0.0F};
        mesh.vertices[1].position = {3.0F, -1.0F, 0.0F};
        mesh.vertices[2].position = {-1.0F, 3.0F, 0.0F};
        mesh.indices = {0, 1, 2};
        shadereditor::ModelTextureSlot diffuse;
        diffuse.shaderUniformName = "texture_diffuse1";
        diffuse.embeddedImageData = bitmap(255, 0, 0);
        shadereditor::ModelTextureSlot normal;
        normal.shaderUniformName = "texture_normal1";
        normal.embeddedImageData = bitmap(0, 255, 0);
        mesh.material.textureSlots = {diffuse, normal};
        model.meshes.push_back(std::move(mesh));
        model.meshInstances.push_back({0, -1});
        REQUIRE(renderer.setActiveModel(std::move(model)));
        session.renderTargetKind = shadereditor::RenderTargetKind::Model;
        session = renderer.renderFrame(shader, session, uniforms, 16, 16);
        REQUIRE(session.frameStatus == shadereditor::FrameStatus::Rendering);

        std::array<unsigned char, 16 * 16 * 4> pixels {};
        glBindTexture(GL_TEXTURE_2D, session.previewTextureId);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        const std::size_t center = (8 * 16 + 8) * 4;
        REQUIRE(pixels[center] > 240);
        REQUIRE(pixels[center + 1] > 240);
        REQUIRE(pixels[center + 2] < 15);
        REQUIRE(glGetError() == GL_NO_ERROR);
    }
    {
        const auto root = std::filesystem::path(SHADEREDITOR_SOURCE_DIR);
        const auto shader = shadereditor::ShaderFileService {}.load(root / "assets" / "shaders" / "textured.glsl");
        auto model = shadereditor::AssimpModelLoader {}.load(root / "assets" / "models" / "Fox" / "Fox.glb");
        REQUIRE(model.success);
        const glm::vec3 center = model.document.boundsCenter();
        const float radius = model.document.boundingRadius();
        const auto uniforms = shadereditor::UniformIntrospectionService {}.discover(shader);
        shadereditor::PreviewRenderer renderer;
        auto session = renderer.updatePreview(shader, "plane", uniforms);
        REQUIRE(session.programStatus == shadereditor::ProgramStatus::Linked);
        REQUIRE(renderer.setActiveModel(std::move(model.document)));
        session.renderTargetKind = shadereditor::RenderTargetKind::Model;
        session.interactionState.setSceneScale(radius);
        session.interactionState.panOffset = center;
        session.backgroundColor = {0.0F, 0.0F, 0.0F, 1.0F};
        session = renderer.renderFrame(shader, session, uniforms, 128, 128);
        REQUIRE(session.frameStatus == shadereditor::FrameStatus::Rendering);

        std::vector<unsigned char> pixels(128 * 128 * 4);
        glBindTexture(GL_TEXTURE_2D, session.previewTextureId);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        std::size_t coloredPixels = 0;
        for (std::size_t i = 0; i < pixels.size(); i += 4) {
            if (pixels[i] > 20 || pixels[i + 1] > 20 || pixels[i + 2] > 20) {
                ++coloredPixels;
            }
        }
        REQUIRE(coloredPixels > 100);
        REQUIRE(glGetError() == GL_NO_ERROR);
    }
}

TEST_CASE("preview renderer updates a valid session") {
    shadereditor::ShaderPairDocument document;
    document.vertexSource = "uniform vec4 u_color; void main(){}";
    document.fragmentSource = "uniform float u_time; void main(){}";
    shadereditor::UniformIntrospectionService introspection;
    const auto uniforms = introspection.discover(document);
    shadereditor::PreviewRenderer renderer;
    const auto session = renderer.updatePreview(document, "cube", uniforms);
    REQUIRE(session.errorMessage.empty());
    REQUIRE(session.selectedPrimitiveId == "cube");
}

TEST_CASE("preview camera produces a stable transform matrix") {
    shadereditor::PreviewInteractionState interaction;
    interaction.orbit(glm::vec2(0.2F, 0.1F));
    interaction.pan(glm::vec2(0.1F, 0.0F));

    shadereditor::PreviewCamera camera;
    const glm::mat4 viewProjection = camera.viewProjection(interaction, 1.0F);

    REQUIRE(viewProjection[0][0] != 0.0F);
}

TEST_CASE("preview camera pan changes the view projection matrix") {
    shadereditor::PreviewCamera camera;
    shadereditor::PreviewInteractionState baseInteraction;
    shadereditor::PreviewInteractionState pannedInteraction;
    pannedInteraction.pan(glm::vec2(0.5F, 0.25F));

    const glm::mat4 baseMatrix = camera.viewProjection(baseInteraction, 1.0F);
    const glm::mat4 pannedMatrix = camera.viewProjection(pannedInteraction, 1.0F);

    REQUIRE(baseMatrix[3][0] != pannedMatrix[3][0]);
}

TEST_CASE("viewport metrics clamp dimensions and compute aspect ratio") {
    const auto metrics = shadereditor::makeViewportMetrics(1920, 1080);
    REQUIRE(metrics.widthPixels == 1920);
    REQUIRE(metrics.heightPixels == 1080);
    REQUIRE(metrics.aspectRatio > 1.77F);
    REQUIRE(metrics.aspectRatio < 1.78F);

    const auto clamped = shadereditor::makeViewportMetrics(0, -10);
    REQUIRE(clamped.widthPixels == 1);
    REQUIRE(clamped.heightPixels == 1);
    REQUIRE(clamped.aspectRatio == 1.0F);
}

TEST_CASE("render metrics report finite non-negative fps") {
    shadereditor::RenderMetrics metrics;
    metrics.recordFrame(0.0F);
    metrics.recordFrame(-1.0F);
    metrics.recordFrame(std::numeric_limits<float>::quiet_NaN());
    REQUIRE(metrics.displayFps() == 0.0F);

    metrics.recordFrame(0.016F);
    REQUIRE(std::isfinite(metrics.displayFps()));
    REQUIRE(metrics.displayFps() > 0.0F);

    for (int frame = 0; frame < 30; ++frame) {
        metrics.recordFrame(1.0F / 60.0F);
    }
    REQUIRE(std::isfinite(metrics.displayFps()));
    REQUIRE(metrics.displayFps() > 0.0F);
}
