#include "rendering/opengl/PreviewRenderer.h"

#include <GLFW/glfw3.h>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include <glm/gtc/type_ptr.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <functional>
#include <numeric>
#include <regex>
#include <string_view>
#include <utility>

namespace shadereditor {
namespace {
std::string formatShaderError(
    const std::string& log,
    const char* stageName,
    const std::vector<ShaderStageLine>&) {
    std::smatch match;
    const std::regex linePattern(R"((?:ERROR:\s*\d+:|0\(|\(|:)\s*(\d+))");
    if (!std::regex_search(log, match, linePattern)) {
        return std::string(stageName) + " shader: " + log;
    }

    return std::string(stageName) + " shader, line " + match[1].str() + ": " + log;
}

GLuint compileShader(
    GLenum type,
    const char* source,
    const char* stageName,
    const std::vector<ShaderStageLine>& lineMap,
    std::string& errorMessage) {
    const GLuint shader = glCreateShader(type);
    std::string sourceWithDocumentLines = source;
    const auto firstNewline = sourceWithDocumentLines.find('\n');
    if (firstNewline != std::string::npos && !lineMap.empty()) {
        sourceWithDocumentLines.insert(
            firstNewline + 1,
            "#line " + std::to_string(lineMap.front().documentLine + 1) + "\n");
    }
    const char* sourceText = sourceWithDocumentLines.c_str();
    glShaderSource(shader, 1, &sourceText, nullptr);
    glCompileShader(shader);

    GLint success = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (success == GL_TRUE) {
        return shader;
    }

    GLint logLength = 0;
    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &logLength);
    std::string log(static_cast<std::size_t>(std::max(logLength, 1)), '\0');
    glGetShaderInfoLog(shader, logLength, nullptr, log.data());
    glDeleteShader(shader);
    errorMessage = formatShaderError(log, stageName, lineMap);
    return 0;
}
}

PreviewRenderer::~PreviewRenderer() { destroyGpuResources(); }

void PreviewRenderer::releaseOpenGlResources() { destroyGpuResources(); }

RenderSession PreviewRenderer::updatePreview(const ShaderPairDocument& document,
                                             const std::string& primitiveId,
                                             const std::vector<UniformDefinition>& uniforms) {
    RenderSession session;
    session.selectedPrimitiveId = primitiveId;

    const auto* primitive = library_.findById(primitiveId);
    if (primitive == nullptr) {
        session.programStatus = ProgramStatus::Failed;
        session.frameStatus = FrameStatus::Error;
        session.errorMessage = "Unknown preview primitive: " + primitiveId;
        return session;
    }

    // Keep the high-level validation path separate from GPU resource creation so unit tests can call it safely.
    const auto compile = shaderProgramService_.compileAndLink(document);
    if (!compile.success) {
        session.programStatus = ProgramStatus::Failed;
        session.frameStatus = FrameStatus::Error;
        session.errorMessage = compile.errorMessage;
        return session;
    }

    session.programStatus = ProgramStatus::Linked;
    session.frameStatus = FrameStatus::Rendering;
    session.previewSummary = "Rendered " + primitive->label;
    for (const auto& uniform : uniforms) {
        session.uniformValues[uniform.name] = uniform.currentValue;
    }

    if (!hasOpenGlContext()) {
        return session;
    }

    std::string gpuError;
    if (!ensureProgram(document, gpuError)) {
        session.programStatus = ProgramStatus::Failed;
        session.frameStatus = FrameStatus::Error;
        session.errorMessage = gpuError;
    }
    return session;
}

RenderSession PreviewRenderer::renderFrame(const ShaderPairDocument& document,
                                           RenderSession session,
                                           const std::vector<UniformDefinition>& uniforms,
                                           int width,
                                           int height) {
    if (!hasOpenGlContext() || width <= 0 || height <= 0) {
        return session;
    }

    if (session.programStatus == ProgramStatus::Failed) {
        return session;
    }

    if (session.renderTargetKind == RenderTargetKind::Model) {
        // The model render path does not depend on the built-in primitive library at all;
        // it draws whatever mesh data setActiveModel() cached.
        if (activeModel_ == nullptr) {
            session.frameStatus = FrameStatus::Error;
            session.errorMessage = "No model has been loaded to render.";
            return session;
        }
        if (program_ == 0 ||
            !ensureFramebuffer(width, height, session.errorMessage) ||
            !ensureModelGpuResources(session.errorMessage)) {
            session.programStatus = ProgramStatus::Failed;
            session.frameStatus = FrameStatus::Error;
            return session;
        }

        beginModelFrame(program_, width, height, session.backgroundColor);
        const int firstMaterialTextureUnit = applyUniforms(program_, session, uniforms);
        // The animator recomputes bone transforms fresh every frame from the current playback
        // time, so animation always reflects Play/Pause/Reset state exactly (no stale caching).
        const std::vector<glm::mat4> boneTransforms =
            skeletalAnimator_.boneTransforms(*activeModel_, session.playback.elapsedSeconds(), session.selectedAnimationIndex, session.animationLoopMode);
        // gBones is identical for every mesh of the model, so it is uploaded once per frame rather
        // than once per mesh (FR-014).
        if (!boneTransforms.empty()) {
            const GLint bonesLocation = glGetUniformLocation(program_, "gBones");
            if (bonesLocation >= 0) {
                glUniformMatrix4fv(bonesLocation, static_cast<GLsizei>(boneTransforms.size()), GL_FALSE,
                                   glm::value_ptr(boneTransforms.front()));
            }
        }

        const ResolvedCamera camera = resolveActiveCamera(session);
        const glm::mat4 baseModelMatrix = previewCamera_.modelMatrix(session.interactionState);

        // The whole node hierarchy is evaluated once per frame rather than once per mesh. Walking
        // it per mesh is O(meshes * nodes) and allocates each time, which dominated frame time on
        // scenes made of many small meshes (planets.fbx: 447 meshes over 255 nodes).
        const bool useNodeTransforms = !activeModel_->hasSkeleton && !activeModel_->sceneNodes.empty();
        const std::vector<glm::mat4> nodeTransforms =
            useNodeTransforms ? skeletalAnimator_.nodeWorldTransforms(*activeModel_, session.playback.elapsedSeconds(),
                                                                     session.selectedAnimationIndex, session.animationLoopMode)
                              : std::vector<glm::mat4>();

        // Draw meshes grouped by material so identical material uniforms and textures are bound
        // once per material instead of once per mesh. Entries are instances, not meshes: a mesh
        // referenced by many nodes must be drawn once per placement. materialSortedMeshOrder()
        // guarantees every opaque instance precedes every transparent one, so depth writes are
        // disabled exactly once, the first time a transparent material is encountered - opaque
        // geometry is fully in the depth buffer by then, so glass correctly blends over/behind it
        // instead of over the (still just clear-colored) framebuffer.
        const std::vector<std::size_t>& drawOrder = materialSortedMeshOrder();
        int boundMaterial = -1;
        GLuint boundVao = 0;
        bool inTransparentPass = false;
        for (const std::size_t instanceIndex : drawOrder) {
            const ModelMeshInstance& instance = activeModel_->meshInstances[instanceIndex];
            ModelMesh& mesh = activeModel_->meshes[instance.meshIndex];

            if (!inTransparentPass && isMaterialTransparent(mesh.material)) {
                inTransparentPass = true;
                glDepthMask(GL_FALSE);
            }

            // Node-level keyframe animation (an object that moves without a skeleton) lives in the
            // mesh's scene-node transform, so it must be folded into the model matrix per instance.
            // Skinned models are deliberately excluded: gBones already bakes the node hierarchy in,
            // and applying it again here would transform those vertices twice.
            glm::mat4 meshModelMatrix = baseModelMatrix;
            if (useNodeTransforms && instance.nodeIndex >= 0 &&
                static_cast<std::size_t>(instance.nodeIndex) < nodeTransforms.size()) {
                meshModelMatrix = baseModelMatrix * nodeTransforms[static_cast<std::size_t>(instance.nodeIndex)];
            }
            uploadMeshTransforms(program_, camera, meshModelMatrix);

            if (mesh.materialIndex < 0 || mesh.materialIndex != boundMaterial) {
                bindMeshMaterial(mesh.material, program_, firstMaterialTextureUnit);
                boundMaterial = mesh.materialIndex;
            }

            const ModelMeshBuffers& buffers = activeModelBuffers_[instance.meshIndex];
            if (buffers.vao != boundVao) {
                glBindVertexArray(buffers.vao);
                boundVao = buffers.vao;
            }
            glDrawElements(GL_TRIANGLES, buffers.indexCount, GL_UNSIGNED_INT, nullptr);
        }

        glBindVertexArray(0);
        glUseProgram(0);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);

        if (!renderPostProcess(session, width, height)) return session;
        session.previewWidth = width;
        session.previewHeight = height;
        session.frameStatus = FrameStatus::Rendering;
        session.errorMessage.clear();
        return session;
    }

    const auto* primitive = library_.findById(session.selectedPrimitiveId);
    if (primitive == nullptr) {
        session.frameStatus = FrameStatus::Error;
        session.errorMessage = "Unknown preview primitive: " + session.selectedPrimitiveId;
        return session;
    }

    if (program_ == 0 ||
        !ensureFramebuffer(width, height, session.errorMessage) ||
        !ensureMesh(*primitive, session.errorMessage)) {
        session.programStatus = ProgramStatus::Failed;
        session.frameStatus = FrameStatus::Error;
        return session;
    }

    renderPrimitive(*primitive, program_, width, height, session.backgroundColor);
    applyUniforms(program_, session, uniforms);
    glDrawArrays(GL_TRIANGLES, 0, meshes_.at(primitive->id).vertexCount);

    glBindVertexArray(0);
    glUseProgram(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    if (!renderPostProcess(session, width, height)) return session;
    session.previewWidth = width;
    session.previewHeight = height;
    session.frameStatus = FrameStatus::Rendering;
    session.errorMessage.clear();
    return session;
}

void PreviewRenderer::destroyGpuResources() {
    for (auto& [_, mesh] : meshes_) {
        if (mesh.vbo != 0) {
            glDeleteBuffers(1, &mesh.vbo);
        }
        if (mesh.uvbo != 0) {
            glDeleteBuffers(1, &mesh.uvbo);
        }
        if (mesh.normalVbo != 0) {
            glDeleteBuffers(1, &mesh.normalVbo);
        }
        if (mesh.tangentVbo != 0) {
            glDeleteBuffers(1, &mesh.tangentVbo);
        }
        if (mesh.biTangentVbo != 0) {
            glDeleteBuffers(1, &mesh.biTangentVbo);
        }
        if (mesh.boneIdVbo != 0) {
            glDeleteBuffers(1, &mesh.boneIdVbo);
        }
        if (mesh.boneWeightVbo != 0) {
            glDeleteBuffers(1, &mesh.boneWeightVbo);
        }
        if (mesh.vao != 0) {
            glDeleteVertexArrays(1, &mesh.vao);
        }
    }
    meshes_.clear();

    if (program_ != 0) {
        glDeleteProgram(program_);
        program_ = 0;
    }
    if (depthStencilBuffer_ != 0) glDeleteTextures(1, &depthStencilBuffer_);
    if (postProgram_ != 0) glDeleteProgram(postProgram_);
    if (postFramebuffer_ != 0) glDeleteFramebuffers(1, &postFramebuffer_);
    if (postColorTexture_ != 0) glDeleteTextures(1, &postColorTexture_);
    if (postVao_ != 0) glDeleteVertexArrays(1, &postVao_);
    if (postVbo_ != 0) glDeleteBuffers(1, &postVbo_);
    depthStencilBuffer_ = postProgram_ = postFramebuffer_ = postColorTexture_ = postVao_ = postVbo_ = 0;
    for (const auto& [_, texture] : textures_) {
        if (texture != 0) {
            glDeleteTextures(1, &texture);
        }
    }
    textures_.clear();

    if (colorTexture_ != 0) {
        glDeleteTextures(1, &colorTexture_);
        colorTexture_ = 0;
    }
    if (framebuffer_ != 0) {
        glDeleteFramebuffers(1, &framebuffer_);
        framebuffer_ = 0;
    }
    framebufferWidth_ = framebufferHeight_ = 0;

    for (auto& buffers : activeModelBuffers_) {
        if (buffers.indexBuffer != 0) {
            glDeleteBuffers(1, &buffers.indexBuffer);
        }
        if (buffers.vertexBuffer != 0) {
            glDeleteBuffers(1, &buffers.vertexBuffer);
        }
        if (buffers.vao != 0) {
            glDeleteVertexArrays(1, &buffers.vao);
        }
    }
    activeModelBuffers_.clear();
    materialSortedOrder_.clear();
    activeModelGpuResourcesReady_ = false;
}

bool PreviewRenderer::hasOpenGlContext() const { return glfwGetCurrentContext() != nullptr; }

bool PreviewRenderer::updatePostProcess(const ShaderPairDocument& document, std::string& errorMessage) {
    const auto validation = shaderProgramService_.compileAndLink(document);
    if (!validation.success) {
        errorMessage = validation.errorMessage;
        return false;
    }
    if (!hasOpenGlContext()) return true;
    const GLuint vertex = compileShader(GL_VERTEX_SHADER, document.vertexSource.c_str(),
                                        "Post-process vertex", document.vertexLineMap, errorMessage);
    if (vertex == 0) return false;
    const GLuint fragment = compileShader(GL_FRAGMENT_SHADER, document.fragmentSource.c_str(),
                                          "Post-process fragment", document.fragmentLineMap, errorMessage);
    if (fragment == 0) {
        glDeleteShader(vertex);
        return false;
    }
    const GLuint program = glCreateProgram();
    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glLinkProgram(program);
    glDeleteShader(vertex);
    glDeleteShader(fragment);
    GLint success = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &success);
    if (success != GL_TRUE) {
        GLint length = 0;
        glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
        std::string log(static_cast<std::size_t>(std::max(length, 1)), '\0');
        glGetProgramInfoLog(program, length, nullptr, log.data());
        glDeleteProgram(program);
        errorMessage = "Post-process link: " + log;
        return false;
    }
    GLint count = 0;
    glGetProgramiv(program, GL_ACTIVE_UNIFORMS, &count);
    for (GLint index = 0; index < count; ++index) {
        char name[256] {};
        GLsizei length = 0;
        GLint size = 0;
        GLenum type = 0;
        glGetActiveUniform(program, static_cast<GLuint>(index), sizeof(name), &length, &size, &type, name);
        std::string_view uniformName(name, static_cast<std::size_t>(length));
        const bool array = uniformName.ends_with("[0]");
        if (array) uniformName.remove_suffix(3);
        GLenum expected = 0;
        if (uniformName == "iChannel0" || uniformName == "iChannel1") expected = GL_SAMPLER_2D;
        else if (uniformName == "iResolution") expected = GL_FLOAT_VEC3;
        else if (uniformName == "iTime") expected = GL_FLOAT;
        if (expected != 0 && (type != expected || size != 1 || array)) {
            errorMessage = "Invalid post-process built-in uniform: " + std::string(uniformName);
            glDeleteProgram(program);
            return false;
        }
    }
    if (postProgram_ != 0) glDeleteProgram(postProgram_);
    postProgram_ = program;
    return true;
}

bool PreviewRenderer::renderPostProcess(RenderSession& session, int width, int height) {
    if (postProgram_ == 0) {
        session.previewTextureId = colorTexture_;
        return true;
    }
    GLint textureLimit = 0;
    glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS, &textureLimit);
    int requiredUnits = 2;
    for (const auto& uniform : postProcessUniforms_) {
        if (uniform.provenance == UniformProvenance::User &&
            std::holds_alternative<std::string>(uniform.currentValue) &&
            glGetUniformLocation(postProgram_, uniform.name.c_str()) >= 0) {
            ++requiredUnits;
        }
    }
    if (requiredUnits > textureLimit) {
        session.frameStatus = FrameStatus::Error;
        session.errorMessage = "Post-processing shader exceeds the available texture units.";
        return false;
    }
    if (postVao_ == 0) {
        constexpr float vertices[] = {-1.0F, -1.0F, 3.0F, -1.0F, -1.0F, 3.0F};
        glGenVertexArrays(1, &postVao_);
        glGenBuffers(1, &postVbo_);
        glBindVertexArray(postVao_);
        glBindBuffer(GL_ARRAY_BUFFER, postVbo_);
        glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, postFramebuffer_);
    glViewport(0, 0, width, height);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glClearColor(0.0F, 0.0F, 0.0F, 0.0F);
    glClear(GL_COLOR_BUFFER_BIT);
    if (applyUniforms(postProgram_, session, postProcessUniforms_, 2, true, &session.errorMessage) < 0) {
        glUseProgram(0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        session.frameStatus = FrameStatus::Error;
        return false;
    }
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, colorTexture_);
    glUniform1i(glGetUniformLocation(postProgram_, "iChannel0"), 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, depthStencilBuffer_);
    glUniform1i(glGetUniformLocation(postProgram_, "iChannel1"), 1);
    glUniform3f(glGetUniformLocation(postProgram_, "iResolution"),
                static_cast<float>(width), static_cast<float>(height), 1.0F);
    glUniform1f(glGetUniformLocation(postProgram_, "iTime"), session.playback.elapsedSeconds());
    glBindVertexArray(postVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glUseProgram(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    session.previewTextureId = postColorTexture_;
    return true;
}

bool PreviewRenderer::ensureProgram(const ShaderPairDocument& document, std::string& errorMessage) {
    if (program_ != 0 && compiledVertexSource_ == document.vertexSource && compiledFragmentSource_ == document.fragmentSource) {
        return true;
    }

    const GLuint vertexShader = compileShader(
        GL_VERTEX_SHADER, document.vertexSource.c_str(), "Vertex", document.vertexLineMap, errorMessage);
    if (vertexShader == 0) {
        return false;
    }

    const GLuint fragmentShader = compileShader(
        GL_FRAGMENT_SHADER, document.fragmentSource.c_str(), "Fragment", document.fragmentLineMap, errorMessage);
    if (fragmentShader == 0) {
        glDeleteShader(vertexShader);
        return false;
    }

    const GLuint nextProgram = glCreateProgram();
    glAttachShader(nextProgram, vertexShader);
    glAttachShader(nextProgram, fragmentShader);
    glLinkProgram(nextProgram);

    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);

    GLint success = GL_FALSE;
    glGetProgramiv(nextProgram, GL_LINK_STATUS, &success);
    if (success != GL_TRUE) {
        GLint logLength = 0;
        glGetProgramiv(nextProgram, GL_INFO_LOG_LENGTH, &logLength);
        std::string log(static_cast<std::size_t>(std::max(logLength, 1)), '\0');
        glGetProgramInfoLog(nextProgram, logLength, nullptr, log.data());
        glDeleteProgram(nextProgram);
        errorMessage = std::move(log);
        return false;
    }

    if (program_ != 0) {
        glDeleteProgram(program_);
    }
    program_ = nextProgram;
    compiledVertexSource_ = document.vertexSource;
    compiledFragmentSource_ = document.fragmentSource;
    return true;
}

bool PreviewRenderer::ensureFramebuffer(int width, int height, std::string& errorMessage) {
    if (framebuffer_ != 0 && framebufferWidth_ == width && framebufferHeight_ == height) {
        return true;
    }

    // Invalidate cached dimensions before allocation: a failed resize must be retried.
    framebufferWidth_ = framebufferHeight_ = 0;
    if (framebuffer_ == 0) {
        glGenFramebuffers(1, &framebuffer_);
    }
    if (colorTexture_ == 0) {
        glGenTextures(1, &colorTexture_);
    }
    if (depthStencilBuffer_ == 0) {
        glGenTextures(1, &depthStencilBuffer_);
    }

    glBindTexture(GL_TEXTURE_2D, colorTexture_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glBindTexture(GL_TEXTURE_2D, depthStencilBuffer_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH24_STENCIL8, width, height, 0,
                 GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTexture_, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, depthStencilBuffer_, 0);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        errorMessage = "Preview framebuffer is incomplete.";
        return false;
    }

    if (postFramebuffer_ == 0) glGenFramebuffers(1, &postFramebuffer_);
    if (postColorTexture_ == 0) glGenTextures(1, &postColorTexture_);
    glBindTexture(GL_TEXTURE_2D, postColorTexture_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindFramebuffer(GL_FRAMEBUFFER, postFramebuffer_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, postColorTexture_, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        errorMessage = "Post-process framebuffer is incomplete.";
        return false;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    framebufferWidth_ = width;
    framebufferHeight_ = height;
    return true;
}

bool PreviewRenderer::ensureMesh(const PreviewPrimitive& primitive, std::string& errorMessage) {
    if (meshes_.contains(primitive.id)) {
        return true;
    }

    if (primitive.vertices.empty()) {
        errorMessage = "Preview primitive has no geometry: " + primitive.id;
        return false;
    }
    if (primitive.texcoords.size() != primitive.vertices.size()) {
        errorMessage = "Preview primitive has invalid UV coordinates: " + primitive.id;
        return false;
    }

    const std::size_t vertexCount = primitive.vertices.size();
    // Primitives never carry skinning data; bone ids/weights are zeroed so the
    // model-shader skinning fallback (totalWeight == 0 -> identity transform) applies.
    const std::vector<glm::uvec4> zeroBoneIds(vertexCount, glm::uvec4 {0U, 0U, 0U, 0U});
    const std::vector<glm::vec4> zeroBoneWeights(vertexCount, glm::vec4 {0.0F, 0.0F, 0.0F, 0.0F});
    const std::vector<glm::vec3>& normals = primitive.normals.size() == vertexCount
        ? primitive.normals
        : std::vector<glm::vec3>(vertexCount, glm::vec3 {0.0F, 0.0F, 1.0F});
    const std::vector<glm::vec3>& tangents = primitive.tangents.size() == vertexCount
        ? primitive.tangents
        : std::vector<glm::vec3>(vertexCount, glm::vec3 {1.0F, 0.0F, 0.0F});
    const std::vector<glm::vec3>& biTangents = primitive.biTangents.size() == vertexCount
        ? primitive.biTangents
        : std::vector<glm::vec3>(vertexCount, glm::vec3 {0.0F, 1.0F, 0.0F});

    MeshBuffers mesh;
    glGenVertexArrays(1, &mesh.vao);
    glGenBuffers(1, &mesh.vbo);
    glGenBuffers(1, &mesh.uvbo);
    glGenBuffers(1, &mesh.normalVbo);
    glGenBuffers(1, &mesh.tangentVbo);
    glGenBuffers(1, &mesh.biTangentVbo);
    glGenBuffers(1, &mesh.boneIdVbo);
    glGenBuffers(1, &mesh.boneWeightVbo);

    glBindVertexArray(mesh.vao);
    glBindBuffer(GL_ARRAY_BUFFER, mesh.vbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(primitive.vertices.size() * sizeof(glm::vec3)), primitive.vertices.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), nullptr);
    glEnableVertexAttribArray(0);

    // Location 1: normal (matches ModelVertex layout so Assimp-family shaders work here too).
    glBindBuffer(GL_ARRAY_BUFFER, mesh.normalVbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(normals.size() * sizeof(glm::vec3)), normals.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), nullptr);
    glEnableVertexAttribArray(1);

    // Location 2: texture coordinates.
    glBindBuffer(GL_ARRAY_BUFFER, mesh.uvbo);
    glBufferData(
        GL_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(primitive.texcoords.size() * sizeof(glm::vec2)),
        primitive.texcoords.data(),
        GL_STATIC_DRAW);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(glm::vec2), nullptr);
    glEnableVertexAttribArray(2);

    // Location 3: tangent.
    glBindBuffer(GL_ARRAY_BUFFER, mesh.tangentVbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(tangents.size() * sizeof(glm::vec3)), tangents.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), nullptr);
    glEnableVertexAttribArray(3);

    // Location 4: bi-tangent.
    glBindBuffer(GL_ARRAY_BUFFER, mesh.biTangentVbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(biTangents.size() * sizeof(glm::vec3)), biTangents.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), nullptr);
    glEnableVertexAttribArray(4);

    // Location 5: bone ids (zeroed; integer attribute).
    glBindBuffer(GL_ARRAY_BUFFER, mesh.boneIdVbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(zeroBoneIds.size() * sizeof(glm::uvec4)), zeroBoneIds.data(), GL_STATIC_DRAW);
    glVertexAttribIPointer(5, 4, GL_UNSIGNED_INT, sizeof(glm::uvec4), nullptr);
    glEnableVertexAttribArray(5);

    // Location 6: bone weights (zeroed; skinning fallback resolves to identity transform).
    glBindBuffer(GL_ARRAY_BUFFER, mesh.boneWeightVbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(zeroBoneWeights.size() * sizeof(glm::vec4)), zeroBoneWeights.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(6, 4, GL_FLOAT, GL_FALSE, sizeof(glm::vec4), nullptr);
    glEnableVertexAttribArray(6);

    glBindVertexArray(0);

    mesh.vertexCount = static_cast<GLsizei>(primitive.vertices.size());
    meshes_.emplace(primitive.id, mesh);
    return true;
}

std::vector<std::string> PreviewRenderer::activeModelAnimationNames() const {
    std::vector<std::string> names;
    if (activeModel_ == nullptr) {
        return names;
    }
    names.reserve(activeModel_->animations.size());
    for (const auto& clip : activeModel_->animations) {
        // Some formats (e.g. FBX) leave clip names blank; fall back to an index-based label so
        // every entry is still selectable and distinguishable in the UI.
        names.push_back(clip.name.empty() ? ("Animation " + std::to_string(names.size())) : clip.name);
    }
    return names;
}

std::vector<std::string> PreviewRenderer::activeModelCameraNames() const {
    std::vector<std::string> names;
    if (activeModel_ == nullptr) {
        return names;
    }
    names.reserve(activeModel_->cameras.size());
    for (const auto& camera : activeModel_->cameras) {
        names.push_back(camera.name.empty() ? ("Camera " + std::to_string(names.size())) : camera.name);
    }
    return names;
}

ResolvedCamera PreviewRenderer::resolveActiveCamera(const RenderSession& session) const {
    const float aspect = framebufferHeight_ > 0 ? static_cast<float>(framebufferWidth_) / static_cast<float>(framebufferHeight_) : 1.0F;

    if (session.renderTargetKind == RenderTargetKind::Model && activeModel_ != nullptr && session.activeCameraIndex >= 0) {
        // Scene cameras use the same near/far scaling rule as the free camera so a model camera
        // never clips geometry the free camera would have shown.
        const float nearPlane = 0.05F * session.interactionState.sceneScale;
        const float farPlane = 200.0F * session.interactionState.sceneScale;
        const auto resolved = modelCameraResolver_.resolve(*activeModel_,
                                                           session.activeCameraIndex,
                                                           session.playback.elapsedSeconds(),
                                                           session.selectedAnimationIndex,
                                                           session.animationLoopMode,
                                                           aspect,
                                                           glm::radians(45.0F),
                                                           nearPlane,
                                                           farPlane);
        if (resolved.has_value()) {
            return *resolved;
        }
        // An invalid index falls through to the free camera rather than failing to render.
    }

    ResolvedCamera freeCamera;
    freeCamera.view = previewCamera_.view(session.interactionState);
    freeCamera.projection = previewCamera_.projection(session.interactionState, aspect);
    freeCamera.position = previewCamera_.position(session.interactionState);
    return freeCamera;
}

bool PreviewRenderer::setActiveModel(ModelDocument document) {
    if (document.meshes.empty()) {
        return false;
    }
    // Any previously loaded model's GPU buffers are stale once the CPU-side document changes;
    // drop them so ensureModelGpuResources() rebuilds everything for the new model next frame.
    for (auto& buffers : activeModelBuffers_) {
        if (buffers.indexBuffer != 0) {
            glDeleteBuffers(1, &buffers.indexBuffer);
        }
        if (buffers.vertexBuffer != 0) {
            glDeleteBuffers(1, &buffers.vertexBuffer);
        }
        if (buffers.vao != 0) {
            glDeleteVertexArrays(1, &buffers.vao);
        }
    }
    activeModelBuffers_.clear();
    materialSortedOrder_.clear();
    activeModelGpuResourcesReady_ = false;
    activeModel_ = std::make_unique<ModelDocument>(std::move(document));
    return true;
}

bool PreviewRenderer::ensureModelGpuResources(std::string& errorMessage) {
    if (activeModelGpuResourcesReady_ || activeModel_ == nullptr) {
        return activeModel_ != nullptr;
    }
    if (!hasOpenGlContext()) {
        errorMessage = "No OpenGL context is available to upload the imported model.";
        return false;
    }

    activeModelBuffers_.resize(activeModel_->meshes.size());
    for (std::size_t meshIndex = 0; meshIndex < activeModel_->meshes.size(); ++meshIndex) {
        const ModelMesh& mesh = activeModel_->meshes[meshIndex];
        ModelMeshBuffers& buffers = activeModelBuffers_[meshIndex];

        glGenVertexArrays(1, &buffers.vao);
        glGenBuffers(1, &buffers.vertexBuffer);
        glGenBuffers(1, &buffers.indexBuffer);

        glBindVertexArray(buffers.vao);
        glBindBuffer(GL_ARRAY_BUFFER, buffers.vertexBuffer);
        glBufferData(
            GL_ARRAY_BUFFER,
            static_cast<GLsizeiptr>(mesh.vertices.size() * sizeof(ModelVertex)),
            mesh.vertices.data(),
            GL_STATIC_DRAW);

        // Attribute layout matches Phoenix's Mesh::setupMesh exactly (see ModelDocument.h):
        // location 0 = aPos, 1 = aNormal, 2 = aTexCoords, 3 = aTangent, 4 = aBiTangent,
        // 5 = aBoneID (integer attribute), 6 = aBoneWeight.
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), reinterpret_cast<void*>(offsetof(ModelVertex, position)));
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), reinterpret_cast<void*>(offsetof(ModelVertex, normal)));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), reinterpret_cast<void*>(offsetof(ModelVertex, texCoords)));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), reinterpret_cast<void*>(offsetof(ModelVertex, tangent)));
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), reinterpret_cast<void*>(offsetof(ModelVertex, biTangent)));
        glEnableVertexAttribArray(4);
        glVertexAttribIPointer(5, 4, GL_UNSIGNED_INT, sizeof(ModelVertex), reinterpret_cast<void*>(offsetof(ModelVertex, boneIds)));
        glEnableVertexAttribArray(5);
        glVertexAttribPointer(6, 4, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), reinterpret_cast<void*>(offsetof(ModelVertex, boneWeights)));
        glEnableVertexAttribArray(6);

        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers.indexBuffer);
        glBufferData(
            GL_ELEMENT_ARRAY_BUFFER,
            static_cast<GLsizeiptr>(mesh.indices.size() * sizeof(unsigned int)),
            mesh.indices.data(),
            GL_STATIC_DRAW);
        buffers.indexCount = static_cast<GLsizei>(mesh.indices.size());

        glBindVertexArray(0);
    }

    activeModelGpuResourcesReady_ = true;
    return true;
}

GLuint PreviewRenderer::textureForPath(const std::filesystem::path& path) {
    const std::string key = path.string();
    const auto cached = textures_.find(key);
    if (cached != textures_.end()) {
        return cached->second;
    }

    int width = 0;
    int height = 0;
    int channels = 0;
    // glTF/Assimp UV coordinates use a top-left image origin, while OpenGL samples texture
    // rows from the bottom. Flip decoded image data once so model UVs remain unchanged and
    // external and embedded textures use the same convention.
    stbi_set_flip_vertically_on_load(1);
    stbi_uc* pixels = stbi_load(key.c_str(), &width, &height, &channels, 4);
    if (pixels == nullptr) {
        return 0;
    }

    const GLuint texture = uploadRgbaTexture(pixels, width, height);
    stbi_image_free(pixels);
    textures_.emplace(key, texture);
    return texture;
}

GLuint PreviewRenderer::textureForEmbeddedData(const std::vector<unsigned char>& encodedBytes) {
    // Embedded (glTF/.glb) textures have no file path, so cache them by a hash of their encoded
    // bytes instead - cheap to compute once per mesh load and stable across frames.
    const std::size_t key = std::hash<std::string_view>{}(
        std::string_view(reinterpret_cast<const char*>(encodedBytes.data()), encodedBytes.size()));
    const std::string cacheKey = "embedded:" + std::to_string(key);
    const auto cached = textures_.find(cacheKey);
    if (cached != textures_.end()) {
        return cached->second;
    }

    int width = 0;
    int height = 0;
    int channels = 0;
    stbi_set_flip_vertically_on_load(1);
    stbi_uc* pixels = stbi_load_from_memory(encodedBytes.data(), static_cast<int>(encodedBytes.size()), &width, &height, &channels, 4);
    if (pixels == nullptr) {
        return 0;
    }

    const GLuint texture = uploadRgbaTexture(pixels, width, height);
    stbi_image_free(pixels);
    textures_.emplace(cacheKey, texture);
    return texture;
}

GLuint PreviewRenderer::uploadRgbaTexture(const unsigned char* pixels, int width, int height) {
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    return texture;
}

int PreviewRenderer::applyUniforms(GLuint program, const RenderSession& session, const std::vector<UniformDefinition>& uniforms,
                                   int firstTextureUnit, bool postProcess, std::string* errorMessage) {
    glUseProgram(program);

    // One resolved camera drives every camera-derived uniform this frame. Because "MVP" is
    // literally projection * view * model, it can never disagree with the individual matrices,
    // and uCameraPos always follows the currently selected camera (free or scene, static or
    // animated) without any cross-frame caching to invalidate.
    if (!postProcess) {
        const ResolvedCamera camera = resolveActiveCamera(session);
        const glm::mat4 modelMatrix = previewCamera_.modelMatrix(session.interactionState);
        uploadMeshTransforms(program, camera, modelMatrix);
    }

    int textureUnit = firstTextureUnit;
    for (const auto& uniform : uniforms) {
        const GLint location = glGetUniformLocation(program, uniform.name.c_str());
        if (location < 0 || (!postProcess && (uniform.name == "MVP" || uniform.name == "uCameraPos" || uniform.name == "model" ||
            uniform.name == "view" || uniform.name == "projection"))) {
            continue;
        }

        // Phoenix auto-uniforms are driven live by the playback clock every frame, overriding
        // whatever stale value might be cached in RenderSession::uniformValues for that name
        // (FR-009/FR-010: the app - not the user - controls t/tend/beat).
        if (uniform.provenance == UniformProvenance::PhoenixAuto) {
            if (uniform.name == "t") {
                glUniform1f(location, session.playback.elapsedSeconds());
            } else if (uniform.name == "tend") {
                glUniform1f(location, session.playback.sectionDurationSeconds());
            } else if (uniform.name == "beat") {
                glUniform1f(location, session.playback.beat());
            } else if (uniform.name == "vpWidth") {
                glUniform1f(location, static_cast<float>(session.viewport.widthPixels));
            } else if (uniform.name == "vpHeight") {
                glUniform1f(location, static_cast<float>(session.viewport.heightPixels));
            } else if (uniform.name == "aspectRatio") {
                glUniform1f(location, session.viewport.aspectRatio);
            }
            // Mat_Ka/Mat_Kd/Mat_Ks/Mat_KsStrenght/gBones are uploaded separately, per active mesh,
            // by the model-rendering path (see renderModel/applyMaterialUniforms) since their
            // values depend on which mesh is currently bound, not on global playback state.
            continue;
        }

        // Upload the exact runtime shape discovered by the uniform metadata layer.
        if (const auto* value = std::get_if<std::string>(&uniform.currentValue)) {
            glActiveTexture(GL_TEXTURE0 + textureUnit);
            if (value->empty()) {
                // No texture selected for this sampler (e.g. switching from an imported model,
                // which leaves its texture_diffuse1/etc. bound to low texture units in GL's global
                // state, back to a built-in primitive whose shader declares the same sampler name
                // but has no texture of its own). Explicitly unbind whatever texture is currently
                // sitting in this unit and point the sampler at it, otherwise the primitive would
                // keep sampling the previous model's texture that happens to still be bound there.
                glBindTexture(GL_TEXTURE_2D, 0);
                glUniform1i(location, textureUnit);
                ++textureUnit;
                continue;
            }
            GLuint texture = 0;
            const auto cached = textures_.find(*value);
            if (cached != textures_.end()) {
                texture = cached->second;
            } else {
                int width = 0;
                int height = 0;
                int channels = 0;
                stbi_uc* pixels = stbi_load(value->c_str(), &width, &height, &channels, 4);
                if (pixels == nullptr) {
                    if (errorMessage != nullptr) {
                        *errorMessage = "Could not load post-processing texture: " + *value;
                        return -1;
                    }
                    continue;
                }
                glGenTextures(1, &texture);
                glBindTexture(GL_TEXTURE_2D, texture);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
                stbi_image_free(pixels);
                textures_.emplace(*value, texture);
            }
            glBindTexture(GL_TEXTURE_2D, texture);
            glUniform1i(location, textureUnit);
            ++textureUnit;
            continue;
        }

        if (const auto* value = std::get_if<bool>(&uniform.currentValue)) {
            glUniform1i(location, *value ? 1 : 0);
            continue;
        }
        if (const auto* value = std::get_if<int>(&uniform.currentValue)) {
            glUniform1i(location, *value);
            continue;
        }
        if (const auto* value = std::get_if<float>(&uniform.currentValue)) {
            glUniform1f(location, *value);
            continue;
        }
        if (const auto* value = std::get_if<glm::vec2>(&uniform.currentValue)) {
            glUniform2fv(location, 1, glm::value_ptr(*value));
            continue;
        }
        if (const auto* value = std::get_if<glm::vec3>(&uniform.currentValue)) {
            glUniform3fv(location, 1, glm::value_ptr(*value));
            continue;
        }
        if (const auto* value = std::get_if<glm::vec4>(&uniform.currentValue)) {
            glUniform4fv(location, 1, glm::value_ptr(*value));
            continue;
        }
        if (const auto* value = std::get_if<glm::mat2>(&uniform.currentValue)) {
            glUniformMatrix2fv(location, 1, GL_FALSE, glm::value_ptr(*value));
            continue;
        }
        if (const auto* value = std::get_if<glm::mat3>(&uniform.currentValue)) {
            glUniformMatrix3fv(location, 1, GL_FALSE, glm::value_ptr(*value));
            continue;
        }
        if (const auto* value = std::get_if<glm::mat4>(&uniform.currentValue)) {
            glUniformMatrix4fv(location, 1, GL_FALSE, glm::value_ptr(*value));
        }
    }
    return textureUnit;
}

void PreviewRenderer::renderPrimitive(const PreviewPrimitive& primitive, GLuint program, int width, int height, const glm::vec4& clearColor) {
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
    glViewport(0, 0, width, height);
    glEnable(GL_DEPTH_TEST);
    // Clear the offscreen target every frame so the ImGui panel always shows a complete preview image.
    glClearColor(clearColor.r, clearColor.g, clearColor.b, clearColor.a);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUseProgram(program);
    glBindVertexArray(meshes_.at(primitive.id).vao);
}

void PreviewRenderer::beginModelFrame(GLuint program, int width, int height, const glm::vec4& clearColor) {
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
    glViewport(0, 0, width, height);
    glEnable(GL_DEPTH_TEST);
    // Imported glTF materials can be genuinely translucent (KHR_materials_transmission glass,
    // alpha-blended paint, etc. - see ModelMaterial::transmissionFactor/opacity), so blending is
    // enabled for the whole model draw. Fully opaque materials output alpha = 1 and are
    // unaffected by this (src-alpha/one-minus-src-alpha blending is a no-op at alpha = 1).
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glClearColor(clearColor.r, clearColor.g, clearColor.b, clearColor.a);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUseProgram(program);
}

void PreviewRenderer::uploadMeshTransforms(GLuint program, const ResolvedCamera& camera, const glm::mat4& modelMatrix) {
    const GLint viewLocation = glGetUniformLocation(program, "view");
    if (viewLocation >= 0) {
        glUniformMatrix4fv(viewLocation, 1, GL_FALSE, glm::value_ptr(camera.view));
    }
    const GLint projectionLocation = glGetUniformLocation(program, "projection");
    if (projectionLocation >= 0) {
        glUniformMatrix4fv(projectionLocation, 1, GL_FALSE, glm::value_ptr(camera.projection));
    }
    const GLint mvpLocation = glGetUniformLocation(program, "MVP");
    if (mvpLocation >= 0) {
        const glm::mat4 mvp = camera.projection * camera.view * modelMatrix;
        glUniformMatrix4fv(mvpLocation, 1, GL_FALSE, glm::value_ptr(mvp));
    }
    const GLint cameraLocation = glGetUniformLocation(program, "uCameraPos");
    if (cameraLocation >= 0) {
        glUniform3fv(cameraLocation, 1, glm::value_ptr(camera.position));
    }
    const GLint modelLocation = glGetUniformLocation(program, "model");
    if (modelLocation >= 0) {
        // Phoenix shaders (bone_animation/bump_mapping/pbr_animation, etc.) declare a "model"
        // uniform for transforming normals/tangents into world space; like MVP/view/projection/
        // uCameraPos this is entirely engine-owned, never user-edited (see FR-012).
        glUniformMatrix4fv(modelLocation, 1, GL_FALSE, glm::value_ptr(modelMatrix));
    }
}

void PreviewRenderer::bindMeshMaterial(ModelMaterial& material, GLuint program, int firstTextureUnit) {
    // Upload the material colors using Phoenix's exact uniform names (FR-016) so bump-mapping,
    // PBR, etc. shaders authored against Phoenix conventions work unmodified against imports.
    const GLint ambientLocation = glGetUniformLocation(program, "Mat_Ka");
    if (ambientLocation >= 0) {
        glUniform3fv(ambientLocation, 1, glm::value_ptr(material.colorAmbient));
    }
    const GLint diffuseLocation = glGetUniformLocation(program, "Mat_Kd");
    if (diffuseLocation >= 0) {
        glUniform3fv(diffuseLocation, 1, glm::value_ptr(material.colorDiffuse));
    }
    const GLint specularLocation = glGetUniformLocation(program, "Mat_Ks");
    if (specularLocation >= 0) {
        glUniform3fv(specularLocation, 1, glm::value_ptr(material.colorSpecular));
    }
    const GLint specularStrengthLocation = glGetUniformLocation(program, "Mat_KsStrenght");
    if (specularStrengthLocation >= 0) {
        glUniform1f(specularStrengthLocation, material.specularStrength);
    }

    // Upload glTF's metallic-roughness workflow values for assets/shaders/model_mega_material.glsl.
    // These come straight from the imported material (AI_MATKEY_METALLIC_FACTOR/ROUGHNESS_FACTOR
    // and whether dedicated metalness/roughness textures were found), overriding whatever the
    // user may have set in the Uniforms panel for these names so imported PBR materials render
    // with their authored values rather than the shader's generic 1.0/false defaults.
    const GLint metallicFactorLocation = glGetUniformLocation(program, "metallicFactor");
    if (metallicFactorLocation >= 0) {
        glUniform1f(metallicFactorLocation, material.metallicFactor);
    }
    const GLint roughnessFactorLocation = glGetUniformLocation(program, "roughnessFactor");
    if (roughnessFactorLocation >= 0) {
        glUniform1f(roughnessFactorLocation, material.roughnessFactor);
    }
    const GLint hasPbrTexturesLocation = glGetUniformLocation(program, "hasPbrTextures");
    if (hasPbrTexturesLocation >= 0) {
        glUniform1i(hasPbrTexturesLocation, material.hasPbrTextures ? 1 : 0);
    }
    const GLint hasDiffuseTextureLocation = glGetUniformLocation(program, "hasDiffuseTexture");
    if (hasDiffuseTextureLocation >= 0) {
        glUniform1i(hasDiffuseTextureLocation, material.hasDiffuseTexture ? 1 : 0);
    }
    const GLint transmissionFactorLocation = glGetUniformLocation(program, "transmissionFactor");
    if (transmissionFactorLocation >= 0) {
        glUniform1f(transmissionFactorLocation, material.transmissionFactor);
    }
    const GLint materialOpacityLocation = glGetUniformLocation(program, "materialOpacity");
    if (materialOpacityLocation >= 0) {
        glUniform1f(materialOpacityLocation, material.opacity);
    }
    const GLint hasNormalMapLocation = glGetUniformLocation(program, "hasNormalMap");
    if (hasNormalMapLocation >= 0) {
        glUniform1i(hasNormalMapLocation, material.hasNormalMap ? 1 : 0);
    }
    const GLint hasEmissiveTextureLocation = glGetUniformLocation(program, "hasEmissiveTexture");
    if (hasEmissiveTextureLocation >= 0) {
        glUniform1i(hasEmissiveTextureLocation, material.hasEmissiveTexture ? 1 : 0);
    }
    const GLint emissiveFactorLocation = glGetUniformLocation(program, "emissiveFactor");
    if (emissiveFactorLocation >= 0) {
        glUniform3fv(emissiveFactorLocation, 1, glm::value_ptr(material.emissiveFactor));
    }
    // Selects Cook-Torrance PBR vs. classic Blinn-Phong shading automatically per material
    // (assets/shaders/model_mega_material.glsl), and whether dedicated specular/height maps exist
    // (spec 008, FR-006).
    const GLint hasPbrWorkflowLocation = glGetUniformLocation(program, "hasPbrWorkflow");
    if (hasPbrWorkflowLocation >= 0) {
        glUniform1i(hasPbrWorkflowLocation, material.hasPbrWorkflow ? 1 : 0);
    }
    const GLint hasSpecularMapLocation = glGetUniformLocation(program, "hasSpecularMap");
    if (hasSpecularMapLocation >= 0) {
        glUniform1i(hasSpecularMapLocation, material.hasSpecularMap ? 1 : 0);
    }
    const GLint hasHeightMapLocation = glGetUniformLocation(program, "hasHeightMap");
    if (hasHeightMapLocation >= 0) {
        glUniform1i(hasHeightMapLocation, material.hasHeightMap ? 1 : 0);
    }

    // Bind every texture slot the material carries, using the exact Phoenix uniform name
    // (e.g. "texture_diffuse1") that AssimpModelLoader assigned for each (see FR-015). Textures
    // may either live on disk (sourcePath) or be embedded directly in the model file (glTF/.glb),
    // in which case embeddedImageData holds the still-encoded bytes to decode instead.
    int textureUnit = firstTextureUnit;
    for (auto& slot : material.textureSlots) {
        const GLint location = glGetUniformLocation(program, slot.shaderUniformName.c_str());
        if (location < 0) {
            continue;
        }
        // ModelTextureSlot::glTextureId memoizes the resolved GL texture for this slot. Without it
        // an embedded texture would be re-hashed over its full encoded byte range on every bind,
        // every frame, just to look up an already-uploaded texture.
        // Uploading a new texture binds it immediately, so select its unit first.
        glActiveTexture(GL_TEXTURE0 + textureUnit);
        GLuint texture = slot.glTextureId;
        if (texture == 0) {
            texture = slot.embeddedImageData.empty() ? textureForPath(slot.sourcePath)
                                                     : textureForEmbeddedData(slot.embeddedImageData);
            slot.glTextureId = texture;
        }
        if (texture == 0) {
            continue;
        }
        glBindTexture(GL_TEXTURE_2D, texture);
        glUniform1i(location, textureUnit);
        ++textureUnit;
    }
}

bool PreviewRenderer::isMaterialTransparent(const ModelMaterial& material) {
    // Mirrors the alpha computed in model_mega_material.glsl's fragment shader
    // (min(materialOpacity, 1 - transmissionFactor)): anything below fully opaque needs blending
    // and must be drawn after - not intermixed with - the opaque geometry.
    const float alpha = std::min(material.opacity, 1.0F - material.transmissionFactor);
    return alpha < 0.999F;
}

const std::vector<std::size_t>& PreviewRenderer::materialSortedMeshOrder() {
    // Computed once per loaded model, not per frame: the material assignment is fixed for the
    // lifetime of the document, so the draw order never changes. Entries index meshInstances, so
    // every placement of an instanced mesh gets drawn.
    if (!materialSortedOrder_.empty() || activeModel_ == nullptr || activeModel_->meshInstances.empty()) {
        return materialSortedOrder_;
    }
    materialSortedOrder_.resize(activeModel_->meshInstances.size());
    std::iota(materialSortedOrder_.begin(), materialSortedOrder_.end(), std::size_t {0});
    // Stable sort keeps the model's authored order within a material group, so draw order stays
    // deterministic (important for meshes that rely on back-to-front blending order). Translucent
    // materials (glass, etc.) are sorted after every opaque one so the opaque pass below can
    // render the whole opaque scene into the depth buffer BEFORE any blended surface samples it -
    // otherwise a windshield drawn before the (still-empty) framebuffer behind it would end up
    // blended against the clear color instead of the dashboard/seats, and its depth write would
    // then incorrectly occlude those opaque meshes once they were finally drawn.
    std::stable_sort(materialSortedOrder_.begin(), materialSortedOrder_.end(),
                     [this](std::size_t lhs, std::size_t rhs) {
                         const auto& meshes = activeModel_->meshes;
                         const auto& instances = activeModel_->meshInstances;
                         const ModelMaterial& lhsMaterial = meshes[instances[lhs].meshIndex].material;
                         const ModelMaterial& rhsMaterial = meshes[instances[rhs].meshIndex].material;
                         const bool lhsTransparent = isMaterialTransparent(lhsMaterial);
                         const bool rhsTransparent = isMaterialTransparent(rhsMaterial);
                         if (lhsTransparent != rhsTransparent) {
                             return rhsTransparent;  // opaque (false) sorts before transparent (true)
                         }
                         return meshes[instances[lhs].meshIndex].materialIndex <
                                meshes[instances[rhs].meshIndex].materialIndex;
                     });
    return materialSortedOrder_;
}
}  // namespace shadereditor
