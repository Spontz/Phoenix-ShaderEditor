#pragma once

#include "editor/ShaderPairDocument.h"
#include "rendering/geometry/PrimitiveLibrary.h"
#include "rendering/models/ModelCameraResolver.h"
#include "rendering/models/ModelDocument.h"
#include "rendering/models/SkeletalAnimator.h"
#include "rendering/opengl/PreviewCamera.h"
#include "rendering/opengl/UniformLocationCache.h"
#include "rendering/shaders/RenderSession.h"
#include "rendering/shaders/ShaderProgramService.h"
#include "rendering/shaders/UniformDefinition.h"

#include <glad/glad.h>

#include <array>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace shadereditor {
// Owns the OpenGL objects required to validate shaders and render the offscreen preview.
class PreviewRenderer {
  public:
    PreviewRenderer() = default;
    ~PreviewRenderer();
    void releaseOpenGlResources();

    // Validates shaders and refreshes CPU-side preview state.
    RenderSession updatePreview(const ShaderPairDocument& document,
                                const std::string& primitiveId,
                                const std::vector<UniformDefinition>& uniforms);
    // Draws the current primitive (or imported model, when session.renderTargetKind == Model)
    // into the preview framebuffer.
    RenderSession renderFrame(const ShaderPairDocument& document,
                              RenderSession session,
                              const std::vector<UniformDefinition>& uniforms,
                              int width,
                              int height);
    bool updatePostProcess(const ShaderPairDocument& document, std::string& errorMessage);
    // View distance of the surface at the center of the last frame (nullopt over the background).
    [[nodiscard]] std::optional<float> viewDistanceAtCenter() const;
    void setPostProcessUniforms(const std::vector<UniformDefinition>& uniforms) {
        postProcessUniforms_ = uniforms;
    }

    // Makes `document` the active render target as RenderTargetKind::Model. The renderer takes
    // ownership of the CPU-side mesh data and lazily creates GPU buffers/textures for it the
    // next time renderFrame() runs. Returns false if the model has no drawable meshes.
    bool setActiveModel(ModelDocument document);
    // True once setActiveModel() has been called successfully at least once, so
    // WorkspaceController::selectModel() can re-activate the cached model without re-importing.
    [[nodiscard]] bool hasLoadedModel() const { return activeModel_ != nullptr; }
    // Names of every animation clip the active model carries (empty if no model is loaded or the
    // model has no animations), in the same order as ModelDocument::animations / RenderSession's
    // selectedAnimationIndex, so panels can populate an animation picker.
    [[nodiscard]] std::vector<std::string> activeModelAnimationNames() const;
    // Names of every camera authored inside the active model (empty if no model is loaded or it
    // has none), in ModelDocument::cameras order so an index matches RenderSession's
    // activeCameraIndex, letting the Render panel populate a camera picker.
    [[nodiscard]] std::vector<std::string> activeModelCameraNames() const;
    // Number of cameras the active model carries; used to clamp a stale camera selection when a
    // different model is loaded.
    [[nodiscard]] std::size_t activeModelCameraCount() const {
        return activeModel_ == nullptr ? 0U : activeModel_->cameras.size();
    }
    // Read-only access to the cached model so WorkspaceController can build a ModelInfoSummary
    // without re-importing the file. Null when no model has been loaded.
    [[nodiscard]] const ModelDocument* activeModel() const { return activeModel_.get(); }
    // Bounds of the loaded model in the pose it is first drawn in (skinned models included), so
    // WorkspaceController can frame it and restore that framing after showing a primitive.
    [[nodiscard]] float activeModelBoundingRadius() const {
        return activeModel_ == nullptr ? 0.0F : modelBounds_.radius;
    }
    [[nodiscard]] glm::vec3 activeModelBoundsCenter() const {
        return activeModel_ == nullptr ? glm::vec3(0.0F) : modelBounds_.center;
    }

  private:
    struct MeshBuffers {
        // GPU handles for one cached primitive mesh. The layout mirrors ModelVertex (position,
        // normal, texCoords, tangent, biTangent, boneIds, boneWeights at locations 0-6) so that
        // any shader written for imported Assimp models (mega/toon/rim/legacy material shaders)
        // renders built-in primitives correctly too, not just the primitive-family shaders.
        GLuint vao {0};
        GLuint vbo {0};
        GLuint uvbo {0};
        GLuint normalVbo {0};
        GLuint tangentVbo {0};
        GLuint biTangentVbo {0};
        GLuint boneIdVbo {0};
        GLuint boneWeightVbo {0};
        GLsizei vertexCount {0};
        glm::vec3 boundsCenter {0.0F};
        float boundsRadius {1.0F};
    };

    // Initial value of one material uniform (vec3 and float use `value`, bool uses `flag`).
    struct MaterialDefault {
        GLint location {-1};
        int components {1};
        std::array<float, 3> value {};
    };

    // Bounding sphere of what is being drawn; lets depth effects work at any scene scale.
    struct SceneBounds {
        glm::vec3 center {0.0F};
        float radius {1.0F};
    };

    // GPU handles + CPU vertex/index counts for one imported ModelMesh.
    struct ModelMeshBuffers {
        GLuint vao {0};
        GLuint vertexBuffer {0};
        GLuint indexBuffer {0};
        GLsizei indexCount {0};
    };

    void destroyGpuResources();
    bool hasOpenGlContext() const;
    // Resolves which camera this frame renders through: the model-authored camera selected in the
    // session (static or keyframe-animated) when it is valid, otherwise the free preview camera.
    // Every camera-derived uniform is then built from this one result so "view", "projection",
    // "MVP" and "uCameraPos" can never describe different cameras (FR-017/FR-017a/FR-017b).
    [[nodiscard]] ResolvedCamera resolveActiveCamera(const RenderSession& session) const;
    bool ensureProgram(const ShaderPairDocument& document, std::string& errorMessage);
    bool ensureFramebuffer(int width, int height, std::string& errorMessage);
    bool ensureMesh(const PreviewPrimitive& primitive, std::string& errorMessage);
    bool ensureModelGpuResources(std::string& errorMessage);
    int applyUniforms(GLuint program, const RenderSession& session, const std::vector<UniformDefinition>& uniforms,
                      int firstTextureUnit = 0, bool postProcess = false, std::string* errorMessage = nullptr);
    bool renderPostProcess(RenderSession& session, const ResolvedCamera& camera, const SceneBounds& bounds,
                           int width, int height);
    // Uploads the camera and per-mesh matrices a material shader declares.
    void uploadMeshTransforms(GLuint program, const ResolvedCamera& camera, const glm::mat4& modelMatrix);
    // Framebuffer the scene pass draws into: the multisampled one when available.
    [[nodiscard]] GLuint sceneFramebuffer() const { return msaaFramebuffer_ != 0 ? msaaFramebuffer_ : framebuffer_; }
    // Copies the multisampled color and depth into the textures the post pass and UI sample.
    void resolveSceneFramebuffer(int width, int height);
    void createMultisampleTargets(int width, int height);
    void destroyModelBuffers();
    // Bounding sphere of the model in the pose it is first drawn in (skinning/node placement).
    [[nodiscard]] SceneBounds computeModelBounds(const ModelDocument& document) const;
    // Binds one material's uniforms and textures. Called once per material group, not per mesh.
    void bindMeshMaterial(ModelMaterial& material, GLuint program, int firstTextureUnit);
    // Mesh indices ordered so that meshes sharing a material are drawn consecutively, with every
    // opaque instance before every transparent one (see materialSortedMeshOrder's definition).
    const std::vector<std::size_t>& materialSortedMeshOrder();
    // True when the material is translucent enough to need blending (KHR_materials_transmission
    // and/or sub-1.0 opacity), used to split the draw order into an opaque then transparent pass.
    static bool isMaterialTransparent(const ModelMaterial& material);
    void renderPrimitive(const PreviewPrimitive& primitive, GLuint program, int width, int height, const glm::vec4& clearColor);
    void beginModelFrame(GLuint program, int width, int height, const glm::vec4& clearColor);
    // Remembers the GLSL initial values of the per-mesh material uniforms of a new program.
    void captureMaterialDefaults(GLuint program);
    // Primitives have no imported material: restore the shader defaults (an imported model may
    // have left its values in the program) and flag the textures the user loaded by hand.
    void applyPrimitiveMaterial(const std::vector<UniformDefinition>& uniforms);
    GLuint textureForPath(const std::filesystem::path& path);
    // Decodes and uploads a texture embedded directly in the model file (glTF/.glb), caching it
    // by a hash of its encoded bytes since it has no file path to key on.
    GLuint textureForEmbeddedData(const std::vector<unsigned char>& encodedBytes);
    // Shared GL texture upload helper for both on-disk and embedded textures (both decode to a
    // tightly-packed RGBA8 pixel buffer via stb_image before reaching this point).
    GLuint uploadRgbaTexture(const unsigned char* pixels, int width, int height);

    PreviewCamera previewCamera_;
    ModelCameraResolver modelCameraResolver_;
    PrimitiveLibrary library_;
    ShaderProgramService shaderProgramService_;
    SkeletalAnimator skeletalAnimator_;
    GLuint program_ {0};
    GLuint framebuffer_ {0};
    GLuint colorTexture_ {0};
    GLuint depthStencilBuffer_ {0};
    GLuint postProgram_ {0};
    GLuint postFramebuffer_ {0};
    GLuint postColorTexture_ {0};
    GLuint postVao_ {0};
    GLuint postVbo_ {0};
    std::vector<UniformDefinition> postProcessUniforms_;
    UniformLocationCache locations_;
    std::vector<MaterialDefault> materialDefaults_;
    GLuint msaaFramebuffer_ {0};
    GLuint msaaColorBuffer_ {0};
    GLuint msaaDepthBuffer_ {0};
    GLuint mipmapSampler_ {0};
    SceneBounds modelBounds_;
    glm::mat4 frameProjection_ {1.0F};  // projection of the last rendered frame
    int framebufferWidth_ {0};
    int framebufferHeight_ {0};
    std::string compiledVertexSource_;
    std::string compiledFragmentSource_;
    std::unordered_map<std::string, MeshBuffers> meshes_;
    std::unordered_map<std::string, GLuint> textures_;

    // The currently loaded imported model (nullptr if none has been loaded yet) and its GPU
    // buffers, cached separately from the built-in primitive path (`meshes_`) so switching
    // between "primitive" and "model" render targets never needs to re-upload either one.
    std::unique_ptr<ModelDocument> activeModel_;
    std::vector<ModelMeshBuffers> activeModelBuffers_;
    // Draw order grouping meshes by material; rebuilt whenever a new model is set.
    std::vector<std::size_t> materialSortedOrder_;
    bool activeModelGpuResourcesReady_ {false};
};
}  // namespace shadereditor
