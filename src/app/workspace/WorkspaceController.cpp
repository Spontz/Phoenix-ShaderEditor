#include "app/workspace/WorkspaceController.h"

#include "rendering/shaders/PostProcessBuiltIns.h"

#include <algorithm>
#include <utility>

namespace shadereditor {
WorkspaceController::WorkspaceController(DiagnosticsState& diagnostics) : diagnostics_(diagnostics) {}

bool WorkspaceController::openShader(const std::filesystem::path& shaderPath) {
    if (editingPostProcess_) return openPostProcessShader(shaderPath);
    try {
        editorState_.attachDocument(fileService_.load(shaderPath));
        diagnostics_.addInfo("Loaded Phoenix shader.");
        return updateShaders();
    } catch (const std::exception& ex) {
        diagnostics_.addError(ex.what());
        return false;
    }
}
bool WorkspaceController::openPostProcessShader(const std::filesystem::path& shaderPath) {
    try {
        postEditorState_.attachDocument(fileService_.load(shaderPath));
        diagnostics_.addInfo("Loaded post-processing shader.");
        const bool previous = editingPostProcess_;
        editingPostProcess_ = true;
        const bool result = updateActiveShader();
        editingPostProcess_ = previous;
        return result;
    } catch (const std::exception& ex) {
        diagnostics_.addError(ex.what());
        return false;
    }
}
bool WorkspaceController::openShaders(const std::filesystem::path& vertexPath, const std::filesystem::path& fragmentPath) {
    try {
        // Loading the shader pair together gives the preview everything it needs in one pass.
        editorState_.attachDocument(fileService_.load(vertexPath, fragmentPath));
        diagnostics_.addInfo("Loaded shader pair.");
        return updateShaders();
    } catch (const std::exception& ex) {
        diagnostics_.addError(ex.what());
        return false;
    }
}

bool WorkspaceController::openVertexShader(const std::filesystem::path& shaderPath) {
    return openShader(shaderPath);
}

bool WorkspaceController::openFragmentShader(const std::filesystem::path& shaderPath) {
    return openShader(shaderPath);
}
bool WorkspaceController::saveShaders() {
    try {
        fileService_.save(editorState().document());
        diagnostics_.addInfo("Saved shader pair.");
        return true;
    } catch (const std::exception& ex) {
        diagnostics_.addError(ex.what());
        return false;
    }
}

void WorkspaceController::discardUnsavedChanges() { editorState().document().isDirty = false; }

bool WorkspaceController::saveShadersAs(const std::filesystem::path& newPath) {
    try {
        fileService_.saveAs(editorState().document(), newPath);
        diagnostics_.addInfo("Saved shader as " + newPath.string() + ".");
        return true;
    } catch (const std::exception& ex) {
        diagnostics_.addError(ex.what());
        return false;
    }
}

bool WorkspaceController::updateActiveShader() {
    if (!editingPostProcess_) return updateShaders();
    diagnostics_.clearShaderErrors("Post-processing");
    auto uniforms = introspectionService_.discover(postEditorState_.document(), true);
    const auto validateBuiltIn = [&](const UniformDefinition& uniform) {
        const PostProcessBuiltIn* builtIn = findPostProcessBuiltIn(uniform.name);
        if (builtIn != nullptr && (uniform.kind != builtIn->glslType || uniform.isArray)) {
            diagnostics_.addError("Post-processing: uniform " + uniform.name + " must be a non-array " +
                                  std::string(builtIn->glslType) + ".");
            return false;
        }
        return true;
    };
    // Validate stages separately so duplicate names cannot hide a type mismatch.
    ShaderPairDocument fragmentOnly;
    fragmentOnly.fragmentSource = postEditorState_.document().fragmentSource;
    for (const auto& uniform : introspectionService_.discover(fragmentOnly, true)) {
        if (!validateBuiltIn(uniform)) return false;
    }
    for (auto& uniform : uniforms) {
        if (!validateBuiltIn(uniform)) return false;
        if (findPostProcessBuiltIn(uniform.name) != nullptr) {
            uniform.provenance = UniformProvenance::PhoenixAuto;
            uniform.editable = false;
        }
    }
    std::string error;
    if (!previewRenderer_.updatePostProcess(postEditorState_.document(), error)) {
        diagnostics_.addError("Post-processing: " + error);
        return false;
    }
    postUniformState_.setDefinitions(uniforms);
    previewRenderer_.setPostProcessUniforms(postUniformState_.definitions());
    diagnostics_.addInfo("Updated post-processing shader.");
    return true;
}

bool WorkspaceController::updateShaders() {
    diagnostics_.clearShaderErrors("Material");
    // Compile first so a failed attempt cannot replace the last valid uniform state.
    const auto previousInteraction = renderSession_.interactionState;
    const auto previousPrimitive = renderSession_.selectedPrimitiveId;
    // updatePreview() always builds a fresh RenderSession, so the model-vs-primitive render
    // target and loaded-model id must be carried across the call explicitly (mirrors how
    // previousInteraction is restored below).
    const auto previousRenderTargetKind = renderSession_.renderTargetKind;
    const auto previousLoadedModelId = renderSession_.loadedModelId;
    const auto previousSelectedAnimationIndex = renderSession_.selectedAnimationIndex;
    const auto previousAnimationLoopMode = renderSession_.animationLoopMode;
    const auto previousActiveCameraIndex = renderSession_.activeCameraIndex;
    const auto previousBackgroundColor = renderSession_.backgroundColor;
    const auto nextSession = previewRenderer_.updatePreview(editorState_.document(), previousPrimitive, uniformState_.definitions());
    if (nextSession.frameStatus == FrameStatus::Error) {
        renderSession_.errorMessage = nextSession.errorMessage;
        diagnostics_.addError("Material: " + renderSession_.errorMessage);
        return false;
    }

    renderSession_ = nextSession;
    renderSession_.interactionState = previousInteraction;
    renderSession_.renderTargetKind = previousRenderTargetKind;
    renderSession_.loadedModelId = previousLoadedModelId;
    renderSession_.selectedAnimationIndex = previousSelectedAnimationIndex;
    renderSession_.animationLoopMode = previousAnimationLoopMode;
    renderSession_.activeCameraIndex = previousActiveCameraIndex;
    renderSession_.backgroundColor = previousBackgroundColor;
    refreshUniforms();
    diagnostics_.addInfo("Updated shader preview.");
    return true;
}

const RenderSession& WorkspaceController::renderPreview(int width, int height) {
    // Compute this frame's delta time from real elapsed wall-clock time so the playback clock
    // advances at the same rate regardless of the UI's frame rate.
    const auto now = std::chrono::steady_clock::now();
    if (lastFrameTime_) {
        const std::chrono::duration<float> delta = now - *lastFrameTime_;
        playbackClock_.advance(delta.count());
        renderMetrics_.recordFrame(delta.count());
    }
    lastFrameTime_ = now;

    renderSession_.viewport = makeViewportMetrics(width, height);
    renderSession_.previewWidth = renderSession_.viewport.widthPixels;
    renderSession_.previewHeight = renderSession_.viewport.heightPixels;
    renderSession_.displayFps = renderMetrics_.displayFps();
    // Publish the up-to-date clock snapshot before rendering so PreviewRenderer can use it to
    // override t/tend/beat uniform values for this frame.
    renderSession_.playback = playbackClock_;
    // Rendering is lazy so frames that only rearrange UI do not rebuild the preview texture needlessly.
    renderSession_ = previewRenderer_.renderFrame(editorState_.document(), renderSession_, uniformState_.definitions(), width, height);
    renderSession_.playback = playbackClock_;
    return renderSession_;
}

void WorkspaceController::playPreview() { playbackClock_.play(); }

void WorkspaceController::pausePreview() { playbackClock_.pause(); }

void WorkspaceController::resetPreview() { playbackClock_.reset(); }

void WorkspaceController::setSectionDuration(float seconds) { playbackClock_.setSectionDurationSeconds(seconds); }

void WorkspaceController::setBpm(float bpm) { playbackClock_.setBpm(bpm); }

void WorkspaceController::setRenderBackgroundColor(const glm::vec4& color) {
    renderSession_.backgroundColor = glm::vec4(
        std::clamp(color.r, 0.0F, 1.0F),
        std::clamp(color.g, 0.0F, 1.0F),
        std::clamp(color.b, 0.0F, 1.0F),
        std::clamp(color.a, 0.0F, 1.0F));
}

bool WorkspaceController::handleKeyChord(const std::string& chord) {
    if (chord == "Ctrl+Enter") {
        return updateActiveShader();
    }
    if (chord == "Ctrl+S") {
        return saveShaders();
    }
    return false;
}

void WorkspaceController::selectPrimitive(const std::string& primitiveId) {
    // Switching back to a primitive leaves any loaded model cached in previewRenderer_ (see
    // selectModel()) so the user can flip back and forth without re-importing.
    const bool wasModel = renderSession_.renderTargetKind == RenderTargetKind::Model;
    renderSession_.renderTargetKind = RenderTargetKind::Primitive;
    // Primitive changes go through the same update path as shader edits to keep diagnostics unified.
    renderSession_.selectedPrimitiveId = primitiveId;
    // Built-in primitives are ~1 unit across, so restore the default (non-model) camera scale;
    // selectModel() below restores the model's own scale when switching back to it.
    renderSession_.interactionState.setSceneScale(1.0F);
    if (wasModel) {
        // Built-in primitives all share one texture set, independent from the model's (FR: "el
        // modelo tiene sus propias texturas, y las primitivas las suyas también"). Only reset
        // when actually leaving model mode - switching between primitives (e.g. plane -> sphere)
        // must keep whatever texture the user assigned, per the user's request.
        uniformState_.clearTextureValues();
        uniformState_.restoreTextureValues(primitiveTextureValues_);
    }
    updateShaders();
}

bool WorkspaceController::openModel(const std::filesystem::path& modelPath) {
    const ModelLoadResult result = modelLoader_.load(modelPath);
    if (!result.success) {
        diagnostics_.addError("Failed to import model: " + result.errorMessage);
        // A failed import must not leave the previous model's statistics on screen as if they
        // described the file the user just tried to open.
        modelInfo_ = ModelInfoSummary {};
        return false;
    }
    // Built while the document is still owned here, so the "Model info" panel reflects exactly
    // what was imported without needing a second Assimp parse.
    ModelInfoSummary summary = buildModelInfoSummary(result.document);
    if (!previewRenderer_.setActiveModel(std::move(result.document))) {
        diagnostics_.addError("Imported model has no drawable meshes: " + modelPath.string());
        modelInfo_ = ModelInfoSummary {};
        return false;
    }
    modelInfo_ = std::move(summary);
    // Frame the camera on the model as it is actually drawn.
    const float boundingRadius = previewRenderer_.activeModelBoundingRadius();
    const glm::vec3 boundsCenter = previewRenderer_.activeModelBoundsCenter();

    // Preserve the primitives' shared manual texture set before it gets cleared below, so
    // switching back to a primitive later (selectPrimitive()) can restore it.
    if (renderSession_.renderTargetKind == RenderTargetKind::Primitive) {
        primitiveTextureValues_ = uniformState_.captureTextureValues();
    }

    renderSession_.renderTargetKind = RenderTargetKind::Model;
    renderSession_.loadedModelId = modelPath.stem().string();
    // Default to playing the first animation clip (if any) so freshly imported animated models
    // behave like before this feature existed; the user can switch clips via selectAnimation().
    renderSession_.selectedAnimationIndex = previewRenderer_.activeModelAnimationNames().empty() ? -1 : 0;
    // A camera index from a previously loaded model is meaningless for this one, so always start
    // on the free camera (Phoenix's CameraNumber < 0) after an import.
    renderSession_.activeCameraIndex = -1;
    // Rescale zoom/orbit/pan sensitivity to this model's size (built-in primitives are ~1 unit
    // across, so a radius near zero would otherwise leave the camera clipped through/miles away
    // from an arbitrarily large or small imported model). setSceneScale() also resets orbit/pan.
    renderSession_.interactionState.setSceneScale(boundingRadius > 0.0F ? boundingRadius : 1.0F, boundsCenter);
    diagnostics_.addInfo("Imported model: " + modelPath.string());
    // A newly imported model must render with its own imported textures (bound per-mesh by
    // PreviewRenderer::bindMeshMaterial), never with a texture the user had loaded by hand for
    // the primitives or a previously active model under a same-named sampler uniform.
    uniformState_.clearTextureValues();
    // Model uniforms (Mat_*/gBones/textures) are bound per-mesh by PreviewRenderer, but the
    // uniform panel still needs to know about any *shader* uniforms (e.g. MVP, custom ones);
    // updateShaders() re-runs introspection against the currently active shader pair.
    return updateShaders();
}

bool WorkspaceController::selectModel() {
    if (!previewRenderer_.hasLoadedModel()) {
        return false;
    }
    // Preserve the primitives' shared manual texture set before it gets cleared below, exactly
    // like openModel() does, so switching back to a primitive later restores it.
    if (renderSession_.renderTargetKind == RenderTargetKind::Primitive) {
        primitiveTextureValues_ = uniformState_.captureTextureValues();
    }
    renderSession_.renderTargetKind = RenderTargetKind::Model;
    // Re-apply the cached model's scale after a primitive selection restored the primitive
    // defaults. This keeps the original AABB-based framing when switching back without loading
    // the model again.
    const float boundingRadius = previewRenderer_.activeModelBoundingRadius();
    renderSession_.interactionState.setSceneScale(boundingRadius > 0.0F ? boundingRadius : 1.0F,
                                                  previewRenderer_.activeModelBoundsCenter());
    // Switching back to the cached model must show its own imported textures again, not any
    // manual texture the user assigned while a primitive was active in between.
    uniformState_.clearTextureValues();
    return updateShaders();
}


void WorkspaceController::selectCamera(int cameraIndex) {
    // Clamp to the free camera when the index does not name a camera the active model actually
    // has, so a stale selection can never be uploaded as view/projection (FR-019).
    const auto cameraCount = static_cast<int>(previewRenderer_.activeModelCameraCount());
    renderSession_.activeCameraIndex = (cameraIndex >= 0 && cameraIndex < cameraCount) ? cameraIndex : -1;
}

void WorkspaceController::applyUniform(const std::string& name, UniformValue value) {
    if (editingPostProcess_) {
        postUniformState_.apply(name, std::move(value));
        previewRenderer_.setPostProcessUniforms(postUniformState_.definitions());
        return;
    }
    // Uniform edits reuse the preview refresh path so the rendered result updates immediately.
    uniformState_.apply(name, std::move(value));
    updateShaders();
}

void WorkspaceController::orbitPreview(const glm::vec2& delta) {
    if (freeCameraLocked()) {
        return;
    }
    renderSession_.interactionState.orbit(delta);
}

void WorkspaceController::lookFrom(const glm::vec3& direction) {
    if (freeCameraLocked()) {
        return;
    }
    renderSession_.interactionState.lookFrom(direction);
}

void WorkspaceController::panPreview(const glm::vec2& delta) {
    if (freeCameraLocked()) {
        return;
    }
    renderSession_.interactionState.pan(delta);
}

void WorkspaceController::zoomPreview(float wheelDelta) {
    if (freeCameraLocked()) {
        return;
    }
    renderSession_.interactionState.zoom(wheelDelta);
}

void WorkspaceController::resetPreviewInteraction() {
    if (freeCameraLocked()) {
        return;
    }
    renderSession_.interactionState.reset();
}

void WorkspaceController::enterFlyMode() {
    if (flying_) {
        return;
    }
    if (usingSceneCamera()) {
        renderSession_.interactionState.placeCamera(renderSession_.viewMatrix);
        renderSession_.activeCameraIndex = -1;
    } else {
        renderSession_.interactionState.levelOut();
    }
    flying_ = true;
}

void WorkspaceController::updateFlyMode(const FlyInput& input) {
    if (!flying_) {
        return;
    }
    constexpr float kRadiansPerPixel = 0.0025F;
    constexpr float kFastMultiplier = 4.0F;
    auto& camera = renderSession_.interactionState;
    camera.changeFlySpeed(input.wheel);
    camera.look(input.mouseDelta * kRadiansPerPixel);
    camera.walk(input.move, input.seconds * (input.fast ? kFastMultiplier : 1.0F));
    if (input.togglePlayback) {
        playbackClock_.isPlaying() ? playbackClock_.pause() : playbackClock_.play();
    }
}

void WorkspaceController::exitFlyMode() {
    if (!flying_) {
        return;
    }
    flying_ = false;
    // Orbit around what is at the center of the screen, so dragging afterwards feels natural.
    auto& camera = renderSession_.interactionState;
    const float scale = camera.sceneScale;
    const auto distance = previewRenderer_.viewDistanceAtCenter();
    camera.setPivotDistance(std::clamp(distance.value_or(scale * 0.5F), 0.05F * scale, 4.0F * scale));
}

void WorkspaceController::refreshUniforms() {
    uniformState_.setDefinitions(introspectionService_.discover(editorState_.document()));
    diagnostics_.addInfo("Discovered " + std::to_string(uniformState_.definitions().size()) + " shader uniforms.");
}
}  // namespace shadereditor
