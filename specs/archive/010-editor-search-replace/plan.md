# Implementation Plan: Shader Editor Navigation and Editing

## Approach

1. Extend the existing vendored `TextEditor` rather than introduce a second
   text buffer: expose literal match/navigation and undoable replacement using
   its existing coordinates, selection and undo records. Preserve UTF-8 and tab
   coordinate conversions and treat replace-all as one undo operation.
2. Reuse the editor's keyboard handling for undo/redo, adding Ctrl+Shift+Z.
   Render non-active selected-text matches behind the text, caching matches
   until selection or content changes.
3. Add a compact search/replace bar to the Shader Editor with focused
   shortcuts, next/previous navigation, replacement and no-match feedback.
   Route formatting through the undoable editor instead of reloading its buffer.
4. Add focused regression tests in the existing test executable, update the
   README, then build/test Debug and Release. Check visible interaction
   manually if desktop interaction is available.

## Constraints

- No new dependencies or OpenGL rendering changes.
- Keep current document synchronization, shader update and file behavior.
- Do not create commits; leave changes for the user.

## Verification

Windows Debug and Release builds and CTest pass, including the optional
OpenGL-backed rendering and keyboard tests. Interactive manual verification
of search-bar focus and scrolling remains outstanding, as does build
verification on other desktop platforms. The specification is closed with
these limitations recorded.
