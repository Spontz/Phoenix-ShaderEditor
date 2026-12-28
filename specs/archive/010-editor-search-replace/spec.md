# Feature Specification: Shader Editor Navigation and Editing

**Feature**: `010-editor-search-replace`  
**Created**: 2026-12-24  
**Status**: Closed — implemented, with manual UI verification outstanding  
**Closed**: 2026-12-28

## User stories

1. As a shader author, I can undo and redo text edits, including replacements
   and formatting, without losing the editor history during normal interaction.
2. When I select non-empty text, every identical occurrence in the document is
   highlighted without changing the text or the active selection.
3. I can search the current shader and navigate forwards or backwards through
   matches, including matches outside the current viewport.
4. I can replace one occurrence or all occurrences in the current shader and
   undo the operation.

## Functional requirements

- Ctrl+Z undoes; Ctrl+Y and Ctrl+Shift+Z redo while the editor has keyboard
  focus. Undo/redo must not affect a separate search input while it is focused.
- Search and Replace controls are available in the Shader Editor. Ctrl+F opens
  Search; Ctrl+H opens Search and Replace. Enter/Shift+Enter navigate matches.
- Matching is literal, case-sensitive, and non-overlapping. Search inputs are
  single-line; occurrence highlighting also supports a multiline selection.
- Next/previous search wraps at document boundaries, selects the match and
  scrolls it into view. An empty query makes navigation and replacement no-ops.
  The interface reports when no occurrences are found.
- Replace operates on a selected exact match or finds the next match first.
  Replace All changes all original matches in one undoable operation. Empty
  replacement is allowed; replacement text is not searched recursively.
- Highlights use a distinct background from the active selection, track edits,
  and disappear when the selection is cleared. They do not dirty the document.
- Search, selection and navigation must not reset undo history or trigger shader
  recompilation. Opening another document resets the editor's undo history.
- Tabs, UTF-8 text, empty documents, matches at boundaries, and missing matches
  must not cause invalid coordinates, infinite loops, or data loss.

## Verification and platform impact

The feature uses the existing C++20/Dear ImGui desktop editor and requires no
new dependencies or changes to the OpenGL rendering pipeline. On Windows,
Debug and Release builds and tests pass, including an OpenGL-backed test of
highlight rendering and simulated undo/redo shortcuts. Automated tests also
cover matching, navigation, replacements and history. Interactive manual
verification of the search bar, scrolling and focus remains outstanding.
Other supported desktop platforms require their own build verification.
Closure does not imply these outstanding checks were performed.
