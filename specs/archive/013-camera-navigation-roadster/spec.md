# Specification: Camera navigation and roadster refinements

**Status:** Closed — implemented, with manual desktop verification outstanding  
**Created:** 2026-12-29  
**Closed:** 2026-12-29

Written after implementation to record work delivered following
[012 depth effects and showcase](../012-depth-effects-showcase/spec.md).

## Goal

Make the free camera intuitive from any angle, let users explore models from the
inside, and correct and enrich the showcase roadster.

## Requirements

### Turntable orbit and axis gizmo

- Orbit turns horizontally around the world up axis and tilts around the camera's
  own horizontal axis, so the horizon stays level. Drag directions stay
  consistent from any angle, including upside down. Previously, after turning the
  view by 180 degrees, vertical drags were inverted.
- Pan moves along the camera's screen axes.
- A gizmo in the top-right corner of the Render image shows the world axes (Y
  up). Clicking an axis views the scene from it, clicking the facing axis flips to
  the opposite side, and dragging the gizmo orbits.
- With a model camera selected, the gizmo only shows the orientation.

### Fly mode

- Start it with **Fly mode (F)**, or `F` with the Render panel focused. The mouse
  is captured and the editor UI ignores mouse and keyboard until leaving.
- The mouse looks around; `W`/`A`/`S`/`D` move, `E`/`Space` go up and `Q`/`C` go
  down. Keys are read by physical position, independent of the keyboard layout.
- `Shift` moves four times faster, the mouse wheel changes the speed, which is
  relative to the scene size, and `P` plays or pauses.
- `Esc`, `F` or losing window focus leaves fly mode.
- A crosshair and a short help text are drawn over the preview.
- Starting from a model camera switches to the free camera at the same position
  and direction.
- Leaving keeps the view and moves the orbit pivot to the surface at the center
  of the screen.
- Orbit, pan, zoom and the gizmo are ignored while flying.
- Geometry close to the camera is not clipped when flying inside a scene, and
  zooming after leaving does not jump back out.

### Roadster

- The side exhausts end ahead of the rear wheel arch without touching the tyres,
  with the flared tail tips facing backwards.
- The windshield base follows the curve of the scuttle, its stanchions are
  anchored to the body and the dashboard stays below the bodywork.
- A detailed cockpit: seven printed gauges with needles, warning lamps, labelled
  switches, ignition key, starter and pull knobs, grab handle, glovebox, chassis
  plate and mirror; a drilled wood-rim steering wheel; gear lever with leather
  boot and shift pattern; hand brake and pedals; ribbed bucket seats with piping,
  stitching and four-point harnesses; trimmed doors, carpet, mats and a fire
  extinguisher.
- The model stays original (no third-party assets or logos) and reproducible from
  scripts in the repository.

## Decisions

- Fly mode drives the existing free camera instead of adding a second camera, so
  both navigation styles share the view.
- Fly input is translated into a window system independent structure
  (`FlyInput`), so navigation can be tested without a mouse or keyboard.
- The cockpit lives in `tools/blender/cobra_interior.py`. Its printed and lit
  details share one texture atlas to limit draw calls.

## Limitations

- Fly mode has no collision detection.
- Taking over a model camera levels its roll and uses the free camera's field of
  view.
- Gauge needles are static.

## Tasks

- [x] Turntable orbit, camera-relative pan and axis gizmo.
- [x] Fly mode, overlay, dynamic near plane and pivot placement on leaving.
- [x] Roadster exhaust and windshield fixes and detailed cockpit.
- [x] Regression tests; Debug and Release pass with OpenGL tests enabled.
- [x] README and roadster documentation.
- [ ] Manually verify navigation with a real mouse and keyboard.

## Verification

Automated tests cover orbit and pan directions, gizmo views and dragging, fly
movement, and entering and leaving fly mode from primitives and model cameras.
Windows Debug and Release builds and CTest pass with
`SHADEREDITOR_TEST_OPENGL=1`.

The roadster was checked with temporary geometry measurements and renders that
are not part of the repository. It has about 227,000 triangles and 20 materials;
frame times were not measured again after the cockpit was added.
