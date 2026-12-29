#include "catch2/catch_test_macros.hpp"

#include "app/workspace/WorkspaceController.h"
#include "rendering/opengl/PreviewRenderer.h"
#include "rendering/shaders/UniformIntrospectionService.h"
#include "services/files/ShaderFileService.h"
#include "ui/panels/ShaderEditorPanel.h"
#include "imgui_color_text_edit/TextEditor.h"

#include <GLFW/glfw3.h>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <chrono>
#include <iostream>
#include <vector>

namespace {
std::filesystem::path postAsset(const char* name) {
    return std::filesystem::path(SHADEREDITOR_SOURCE_DIR) / "assets" / "shaders" / "post" / name;
}

shadereditor::ShaderPairDocument postShader(const std::string& fragment) {
    shadereditor::ShaderPairDocument document;
    document.vertexSource =
        "#version 460 core\nlayout(location=0) in vec2 aPos; out vec2 uv;"
        "void main(){uv=aPos*0.5+0.5;gl_Position=vec4(aPos,0,1);}";
    document.fragmentSource = "#version 460 core\nin vec2 uv;out vec4 color;\n" + fragment;
    return document;
}

bool openGlTestsEnabled() {
    const char* enabled = std::getenv("SHADEREDITOR_TEST_OPENGL");
    return enabled != nullptr && std::string(enabled) == "1";
}

// Hidden core-profile window so renderer tests can issue real GL calls.
struct HiddenContext {
    GLFWwindow* window {nullptr};
    HiddenContext() {
        REQUIRE(glfwInit() == GLFW_TRUE);
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        window = glfwCreateWindow(64, 64, "renderer test", nullptr, nullptr);
        REQUIRE(window != nullptr);
        glfwMakeContextCurrent(window);
        REQUIRE(gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress)) != 0);
    }
    ~HiddenContext() {
        if (window) glfwDestroyWindow(window);
        glfwTerminate();
    }
};

std::vector<unsigned char> readImage(const shadereditor::RenderSession& session, int width, int height) {
    std::vector<unsigned char> image(static_cast<std::size_t>(width * height * 4));
    glBindTexture(GL_TEXTURE_2D, session.previewTextureId);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, image.data());
    return image;
}
}

TEST_CASE("post-processing documents and uniforms remain independent") {
    shadereditor::DiagnosticsState diagnostics;
    shadereditor::WorkspaceController workspace(diagnostics);
    const auto root = std::filesystem::path(SHADEREDITOR_SOURCE_DIR);
    REQUIRE(workspace.openShader(root / "assets" / "shaders" / "model_basic.glsl"));
    const auto materialSource = workspace.editorState().document().source;
    REQUIRE(workspace.openPostProcessShader(postAsset("post_color_grade.glsl")));
    REQUIRE(!workspace.editingPostProcess());
    shadereditor::ShaderEditorPanel materialPanel(workspace);
    shadereditor::ShaderEditorPanel postPanel(workspace);
    TextEditor materialEditor;
    TextEditor postEditor;
    materialPanel.synchronizeText(materialEditor, materialSource);
    const auto materialEditorText = materialEditor.GetText();
    REQUIRE(materialEditor.ReplaceNext("main", "materialMain"));
    materialPanel.applyTextChanges(materialEditor);
    workspace.setEditingPostProcess(true);
    const auto postSource = workspace.editorState().document().source;
    REQUIRE(postSource != materialSource);
    bool tintFound = false;
    for (const auto& uniform : workspace.uniformState().definitions()) {
        if (uniform.name == "tint") tintFound = true;
        if (uniform.name == "iChannel0") REQUIRE(!uniform.editable);
    }
    REQUIRE(tintFound);
    postPanel.synchronizeText(postEditor, postSource);
    const auto postEditorText = postEditor.GetText();
    REQUIRE(postEditor.ReplaceNext("main", "postMain"));
    postPanel.applyTextChanges(postEditor);
    REQUIRE(materialEditor.CanUndo());
    REQUIRE(postEditor.CanUndo());
    postEditor.Undo();
    postPanel.applyTextChanges(postEditor);
    workspace.applyUniform("saturation", 0.3F);
    workspace.setEditingPostProcess(false);
    materialEditor.Undo();
    materialPanel.applyTextChanges(materialEditor);
    REQUIRE(workspace.editorState().document().source == materialEditorText);
    REQUIRE(materialEditor.CanRedo());
    workspace.editorState().attachDocument(workspace.editorState().document());
    materialPanel.synchronizeText(materialEditor, workspace.editorState().document().source);
    REQUIRE(!materialEditor.CanUndo());
    REQUIRE(!materialEditor.CanRedo());
    workspace.setEditingPostProcess(true);
    REQUIRE(workspace.editorState().document().source == postEditorText);
    bool valuePreserved = false;
    for (const auto& uniform : workspace.uniformState().definitions()) {
        if (uniform.name == "saturation") valuePreserved = std::get<float>(uniform.currentValue) == 0.3F;
    }
    REQUIRE(valuePreserved);
    workspace.editorState().updateSource(postSource + "\nuniform float iTime;\n");
    REQUIRE(workspace.updateActiveShader());
    workspace.editorState().updateSource(postSource + "\nuniform vec2 iTime;\n");
    REQUIRE(!workspace.updateActiveShader());
    REQUIRE(!diagnostics.shaderErrors().empty());
    workspace.editorState().updateSource(postSource + "\nuniform sampler2D iChannel1[2];\n");
    REQUIRE(!workspace.updateActiveShader());
    workspace.setEditingPostProcess(false);
    REQUIRE(workspace.updateActiveShader());
    REQUIRE(!diagnostics.shaderErrors().empty());
    workspace.setEditingPostProcess(true);
    workspace.editorState().updateSource(postSource);
    REQUIRE(workspace.updateActiveShader());
    REQUIRE(diagnostics.shaderErrors().empty());
}

TEST_CASE("every bundled shader compiles and renders without OpenGL errors") {
    if (!openGlTestsEnabled()) return;
    const HiddenContext context;
    const auto shaders = std::filesystem::path(SHADEREDITOR_SOURCE_DIR) / "assets" / "shaders";
    shadereditor::PreviewRenderer renderer;
    const auto basic = shadereditor::ShaderFileService {}.load(shaders / "model_basic.glsl");
    for (const auto& entry : std::filesystem::recursive_directory_iterator(shaders)) {
        if (entry.path().extension() != ".glsl") continue;
        const bool post = entry.path().parent_path().filename() == "post";
        const auto document = shadereditor::ShaderFileService {}.load(entry.path());
        const auto material = post ? basic : document;
        const auto uniforms = shadereditor::UniformIntrospectionService {}.discover(material);
        std::string error;
        if (post) {
            const bool compiled = renderer.updatePostProcess(document, error);
            if (!compiled) std::cerr << entry.path() << ": " << error << '\n';
            REQUIRE(compiled);
        }
        auto session = renderer.updatePreview(material, "torus", uniforms);
        if (session.programStatus != shadereditor::ProgramStatus::Linked) {
            std::cerr << entry.path() << ": " << session.errorMessage << '\n';
        }
        REQUIRE(session.programStatus == shadereditor::ProgramStatus::Linked);
        session = renderer.renderFrame(material, session, uniforms, 48, 32);
        REQUIRE(session.frameStatus == shadereditor::FrameStatus::Rendering);
        REQUIRE(glGetError() == GL_NO_ERROR);
    }
}

TEST_CASE("imported materials do not leak onto primitives") {
    if (!openGlTestsEnabled()) return;
    const HiddenContext context;
    const auto root = std::filesystem::path(SHADEREDITOR_SOURCE_DIR) / "assets";
    const auto mega = shadereditor::ShaderFileService {}.load(root / "shaders" / "model_mega_material.glsl");
    const auto uniforms = shadereditor::UniformIntrospectionService {}.discover(mega);
    const auto renderPrimitive = [&](shadereditor::PreviewRenderer& renderer) {
        auto session = renderer.updatePreview(mega, "sphere", uniforms);
        session = renderer.renderFrame(mega, session, uniforms, 32, 32);
        REQUIRE(session.frameStatus == shadereditor::FrameStatus::Rendering);
        return readImage(session, 32, 32);
    };

    shadereditor::PreviewRenderer fresh;
    const auto expected = renderPrimitive(fresh);

    shadereditor::PreviewRenderer renderer;
    auto model = shadereditor::AssimpModelLoader {}.load(root / "models" / "Fox" / "Fox.glb");
    REQUIRE(model.success);
    REQUIRE(renderer.setActiveModel(std::move(model.document)));
    auto session = renderer.updatePreview(mega, "sphere", uniforms);
    session.renderTargetKind = shadereditor::RenderTargetKind::Model;
    session = renderer.renderFrame(mega, session, uniforms, 32, 32);
    REQUIRE(session.frameStatus == shadereditor::FrameStatus::Rendering);
    REQUIRE(renderPrimitive(renderer) == expected);
}

TEST_CASE("fly mode takes over scene cameras and pivots on the surface when leaving") {
    if (!openGlTestsEnabled()) return;
    const HiddenContext context;
    const auto root = std::filesystem::path(SHADEREDITOR_SOURCE_DIR) / "assets";
    shadereditor::DiagnosticsState diagnostics;
    shadereditor::WorkspaceController workspace(diagnostics);
    REQUIRE(workspace.openShader(root / "shaders" / "model_basic.glsl"));
    const auto view = [&] { return workspace.renderPreview(64, 64).viewMatrix; };
    const auto sameView = [](const glm::mat4& a, const glm::mat4& b) {
        for (int column = 0; column < 4; ++column) {
            if (glm::distance(a[column], b[column]) > 1e-3F) return false;
        }
        return true;
    };

    // Primitive: leaving puts the orbit pivot on the sphere (distance 4 - radius 1).
    workspace.selectPrimitive("sphere");
    const glm::mat4 orbitView = view();
    workspace.enterFlyMode();
    REQUIRE(workspace.flying());
    workspace.orbitPreview({1.0F, 1.0F});
    workspace.zoomPreview(3.0F);
    REQUIRE(sameView(view(), orbitView));
    workspace.exitFlyMode();
    REQUIRE(std::abs(workspace.renderSession().interactionState.cameraDistance - 3.0F) < 0.05F);
    REQUIRE(sameView(view(), orbitView));

    // Scene camera: flying starts from its view and continues with the free camera.
    REQUIRE(workspace.openModel(root / "models" / "CobraRoadster" / "CobraRoadster.glb"));
    workspace.selectCamera(1);
    const glm::mat4 sceneView = view();
    workspace.enterFlyMode();
    REQUIRE(workspace.selectedCameraIndex() == -1);
    REQUIRE(sameView(view(), sceneView));
    shadereditor::FlyInput input;
    input.move = {0.0F, 0.0F, 1.0F};
    input.seconds = 0.5F;
    input.togglePlayback = true;
    const bool wasPlaying = workspace.playbackClock().isPlaying();
    workspace.updateFlyMode(input);
    REQUIRE(workspace.playbackClock().isPlaying() != wasPlaying);
    REQUIRE(!sameView(view(), sceneView));
    workspace.exitFlyMode();
    REQUIRE(!workspace.flying());
    workspace.releaseOpenGlResources();
}

TEST_CASE("post-processing renders identity depth time and filters") {
    if (!openGlTestsEnabled()) return;
    const HiddenContext context;

    shadereditor::PreviewRenderer renderer;
    const auto root = std::filesystem::path(SHADEREDITOR_SOURCE_DIR);
    const auto material = shadereditor::ShaderFileService {}.load(root / "assets" / "shaders" / "model_basic.glsl");
    auto session = renderer.updatePreview(material, "sphere", {});
    REQUIRE(session.programStatus == shadereditor::ProgramStatus::Linked);
    session.backgroundColor = {0.15F, 0.25F, 0.35F, 1.0F};
    const auto render = [&](int width, int height) {
        session = renderer.renderFrame(material, session, {}, width, height);
        REQUIRE(session.frameStatus == shadereditor::FrameStatus::Rendering);
        std::vector<unsigned char> image(static_cast<std::size_t>(width * height * 4));
        glBindTexture(GL_TEXTURE_2D, session.previewTextureId);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, image.data());
        REQUIRE(glGetError() == GL_NO_ERROR);
        return image;
    };
    const auto original = render(64, 64);
    std::string error;
    REQUIRE(renderer.updatePostProcess(shadereditor::ShaderFileService {}.load(postAsset("post_passthrough.glsl")), error));
    REQUIRE(render(64, 64) == original);
    REQUIRE(renderer.updatePostProcess(shadereditor::ShaderFileService {}.load(postAsset("post_color_grade.glsl")), error));
    const auto grade = render(64, 64);
    REQUIRE(grade != original);
    auto bad = postShader("void main(){ this_is_invalid; }");
    REQUIRE(!renderer.updatePostProcess(bad, error));
    REQUIRE(!error.empty());
    REQUIRE(render(64, 64) == grade);
    REQUIRE(renderer.updatePostProcess(postShader(
        "uniform sampler2D iChannel1; uniform vec3 iResolution; uniform float iTime;"
        "void main(){ color=vec4(texture(iChannel1,uv).r,iResolution.x/255.0,iTime,1.0); }"), error));
    session.playback.reset();
    session.playback.play();
    session.playback.advance(0.25F);
    const auto depth = render(64, 64);
    REQUIRE(depth[0] == 255);
    REQUIRE(depth[1] == 64);
    REQUIRE(depth[2] >= 63);
    REQUIRE(depth[2] <= 64);
    bool geometryDepth = false;
    for (std::size_t i = 0; i < depth.size(); i += 4) {
        if (depth[i] < 255) geometryDepth = true;
    }
    REQUIRE(geometryDepth);
    const auto resized = render(96, 48);
    REQUIRE(resized[0] == 255);
    REQUIRE(resized[1] == 96);
    const auto fixedTime = resized;
    session.playback.pause();
    session.playback.advance(1.0F);
    REQUIRE(render(96, 48) == fixedTime);
    session.playback.play();
    session.playback.advance(0.25F);
    REQUIRE(render(96, 48) != fixedTime);
    REQUIRE(!renderer.updatePostProcess(postShader(
        "uniform vec2 iResolution; void main(){color=vec4(iResolution,0,1);}"), error));
    REQUIRE(render(96, 48)[1] == 96);

    struct TemporaryImage {
        std::filesystem::path path;
        ~TemporaryImage() { std::error_code ignored; std::filesystem::remove(path, ignored); }
    } imageFile {std::filesystem::temp_directory_path() /
        ("shadereditor-post-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".bmp")};
    std::vector<unsigned char> bitmap(58, 0);
    bitmap[0] = 'B'; bitmap[1] = 'M'; bitmap[2] = 58; bitmap[10] = 54;
    bitmap[14] = 40; bitmap[18] = 1; bitmap[22] = 1; bitmap[26] = 1; bitmap[28] = 24;
    bitmap[55] = 200;
    std::ofstream output(imageFile.path, std::ios::binary);
    REQUIRE(output.is_open());
    output.write(reinterpret_cast<const char*>(bitmap.data()), static_cast<std::streamsize>(bitmap.size()));
    output.close();
    REQUIRE(!output.fail());
    REQUIRE(renderer.updatePostProcess(postShader(
        "uniform sampler2D iChannel0; uniform sampler2D extra;"
        "void main(){color=vec4(texture(iChannel0,uv).r,texture(extra,vec2(0.5)).g,0,1);}"), error));
    shadereditor::UniformDefinition extra;
    extra.name = "extra";
    extra.kind = "sampler2D";
    extra.currentValue = imageFile.path.string();
    renderer.setPostProcessUniforms({extra});
    const auto sampled = render(64, 64);
    REQUIRE(sampled[1] >= 199);
    REQUIRE(sampled[1] <= 201);
    REQUIRE(sampled[0] == original[0]);
    extra.currentValue = imageFile.path.string() + ".missing";
    renderer.setPostProcessUniforms({extra});
    session = renderer.renderFrame(material, session, {}, 64, 64);
    REQUIRE(session.frameStatus == shadereditor::FrameStatus::Error);
    REQUIRE(!session.errorMessage.empty());
    renderer.setPostProcessUniforms({});
    REQUIRE(renderer.updatePostProcess(shadereditor::ShaderFileService {}.load(postAsset("post_passthrough.glsl")), error));
    const auto unfiltered = render(96, 48);
    for (const char* name : {"post_edges.glsl", "post_ascii.glsl"}) {
        REQUIRE(renderer.updatePostProcess(shadereditor::ShaderFileService {}.load(postAsset(name)), error));
        const auto effect = render(96, 48);
        REQUIRE(effect.size() == 96 * 48 * 4);
        REQUIRE(effect != unfiltered);
    }

    REQUIRE(renderer.updatePostProcess(postShader(
        "uniform sampler2D iChannel1;"
        "void main(){float d=texture(iChannel1,uv).r; color=vec4(vec3(d < 1.0 ? 0.0 : 1.0),1.0);}"), error));
    const auto depthMask = render(96, 48);
    REQUIRE(renderer.updatePostProcess(shadereditor::ShaderFileService {}.load(postAsset("post_depth_contours.glsl")), error));
    const auto contours = render(96, 48);
    std::size_t changedGeometry = 0;
    std::size_t brightLines = 0;
    std::size_t background = 0;
    for (std::size_t i = 0; i < contours.size(); i += 4) {
        REQUIRE(contours[i + 3] == unfiltered[i + 3]);
        const bool changed = contours[i] != unfiltered[i] || contours[i + 1] != unfiltered[i + 1] ||
                             contours[i + 2] != unfiltered[i + 2];
        if (depthMask[i] == 255) {
            ++background;
            REQUIRE(!changed);
        } else {
            if (changed) ++changedGeometry;
            if (contours[i + 2] > 100 && contours[i + 2] > contours[i]) ++brightLines;
        }
    }
    REQUIRE(background > 0);
    REQUIRE(changedGeometry > 0);
    // Isolines must be visible even on a small primitive, but not flood it.
    REQUIRE(brightLines > 0);
    REQUIRE(brightLines < changedGeometry);
    session.playback.pause();
    session.playback.advance(1.0F);
    REQUIRE(render(96, 48) == contours);
    session.playback.play();
    session.playback.advance(0.5F);
    REQUIRE(render(96, 48) != contours);
    shadereditor::UniformDefinition strength;
    strength.name = "contourStrength";
    strength.kind = "float";
    strength.currentValue = 0.0F;
    renderer.setPostProcessUniforms({strength});
    REQUIRE(render(96, 48) == unfiltered);
    renderer.setPostProcessUniforms({});

    // Camera built-ins: the sphere (radius 1, camera distance 4) is nearest at distance 3.
    REQUIRE(renderer.updatePostProcess(postShader(
        "uniform sampler2D iChannel1; uniform mat4 iProjection; uniform vec2 iSceneDepthRange;"
        "void main(){float d=texture(iChannel1,uv).r; float dist=iProjection[3][2]/(d*2.0-1.0+iProjection[2][2]);"
        "color=vec4(dist/8.0, (dist-iSceneDepthRange.x)/(iSceneDepthRange.y-iSceneDepthRange.x), 0, 1);}"), error));
    const auto distances = render(65, 65);
    const std::size_t center = (32 * 65 + 32) * 4;
    REQUIRE(std::abs(static_cast<int>(distances[center]) - 96) <= 2);
    REQUIRE(distances[center + 1] <= 8);

    auto model = shadereditor::AssimpModelLoader {}.load(root / "assets" / "models" / "Fox" / "Fox.glb");
    REQUIRE(model.success);
    REQUIRE(!model.document.animations.empty());
    const auto textured = shadereditor::ShaderFileService {}.load(root / "assets" / "shaders" / "model_hatching_material.glsl");
    const auto modelUniforms = shadereditor::UniformIntrospectionService {}.discover(textured);
    session = renderer.updatePreview(textured, "plane", modelUniforms);
    REQUIRE(session.programStatus == shadereditor::ProgramStatus::Linked);
    session.interactionState.setSceneScale(model.document.boundingRadius());
    session.interactionState.panOffset = model.document.boundsCenter();
    REQUIRE(renderer.setActiveModel(std::move(model.document)));
    session.renderTargetKind = shadereditor::RenderTargetKind::Model;
    session.selectedAnimationIndex = 0;
    REQUIRE(renderer.updatePostProcess(shadereditor::ShaderFileService {}.load(postAsset("post_passthrough.glsl")), error));
    const auto renderModel = [&]() {
        session = renderer.renderFrame(textured, session, modelUniforms, 128, 128);
        REQUIRE(session.frameStatus == shadereditor::FrameStatus::Rendering);
        std::vector<unsigned char> image(128 * 128 * 4);
        glBindTexture(GL_TEXTURE_2D, session.previewTextureId);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, image.data());
        REQUIRE(glGetError() == GL_NO_ERROR);
        return image;
    };
    session.playback.reset();
    const auto before = renderModel();
    session.playback.play();
    session.playback.advance(0.5F);
    REQUIRE(before != renderModel());
}
