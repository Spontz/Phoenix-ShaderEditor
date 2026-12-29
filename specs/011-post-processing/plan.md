# Plan: Two-pass shader preview

1. Keep existing Phoenix parsing and shader documents, adding separate
   post-processing document, uniform and editor state. Make every editor action
   target the selected tab; retain independent undo histories.
2. Allocate a sampleable scene depth attachment and distinct post-process output.
   Compile and retain material and post-process programs independently.
   Render the scene once, then draw the full-screen post-process pass using the
   scene textures. Handle resizing and GPU cleanup alongside existing resources.
3. Reserve and validate the post-process built-ins, bind the scene textures on
   dedicated units, and apply independent user values without collisions.
4. Add a pass-through default and documented color, edge and ASCII examples.
5. Test actual OpenGL output, depth, time, resizing, independent editor state
   and failures; run Debug and Release, including optional OpenGL tests.

Do not create commits. Preserve the existing material pipeline and saved shaders.

## Verification

Windows Debug and Release builds and OpenGL-backed CTest passed. Manual
desktop testing of tabs, file dialogs and visual effects remains outstanding.
