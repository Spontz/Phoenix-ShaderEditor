# ShaderEditor Development Guidelines

Auto-generated from all feature plans. Last updated: 2026-12-29

## Active Technologies

- C++20 + OpenGL 4.6, GLFW, Dear ImGui, GLM, glad, stb, Assimp, native file dialogs
- Blender 5.2 (optional) to regenerate the showcase models

## Project Structure

```text
assets/   Shaders (model_*.glsl, post/post_*.glsl) and models
docs/     Uniform reference and screenshots
src/      Application, workspace, rendering, UI
tests/    Catch2 tests
tools/    Blender model generators
specs/    Feature specifications (finished ones in specs/archive/)
```

## Commands

```powershell
cmake --preset default
cmake --build --preset default
$env:SHADEREDITOR_TEST_OPENGL = "1"; ctest --preset default
```

## Code Style

C++20: Follow standard conventions. Documentation and code comments are written in English.

## Constitution Alignment

- Code quality gates that MUST pass for active technologies
- Required test layers and how to run them
- UX consistency rules for active user-facing surfaces
- Performance budgets and measurement commands for current features

## Recent Changes

- 013-camera-navigation-roadster: turntable orbit, axis gizmo, fly mode, roadster fixes and cockpit
- 012-depth-effects-showcase: depth/camera post inputs, SSAO and new effects, debug shaders, showcase models
- 011-post-processing: two-pass material and post-processing preview
- 001-shader-editor: Added C++20 + OpenGL, GLFW, Dear ImGui, GLM, glad, native file dialogs

<!-- MANUAL ADDITIONS START -->
<!-- MANUAL ADDITIONS END -->
