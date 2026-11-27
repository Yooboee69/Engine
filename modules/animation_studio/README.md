# Animation Studio (VOXEL ENGINE, made by ANTISPIRAL)

A stand-alone animation window. It is **not a dock**: press **Animation** in the editor title bar and a
separate, non-modal window opens on top of the editor (the Scene tree and 3D viewport stay usable
while it is open). Close it with the Close button or Escape.

It edits the normal Godot `Animation` resources of an `AnimationPlayer`, so everything it makes works
with existing scenes, scripts and the stock Animation panel.

## How to use it

1. Open a scene that has an **AnimationPlayer** (add one in the Scene dock if needed).
2. Press **Animation** in the title bar. Pick the player, then pick an animation or press **New**.
3. Select a node in the Scene tree, move the playhead (click the ruler), move/rotate/scale the node,
   then **Key Selected Node → Position / Rotation / Scale / Visibility / Color / Any property**.
4. Drag keys on the dope sheet, box-select, copy/paste, change easing, press **Play**.

Everything is one undoable editor action (Ctrl+Z in the main editor).

| Key / mouse | Does |
|---|---|
| Click ruler, drag | Move the playhead (previews the pose in the scene) |
| Click / Shift+click / drag empty area | Select key / toggle key / box select |
| Drag selected keys | Move keys (snaps to frames, never below 0 or past the end) |
| Click a track name | Make it the active track (target of Paste, Key Track, Track Mode) |
| K | Key the active track from the node's current value |
| Ctrl+C / Ctrl+V / Ctrl+D | Copy / paste at playhead / duplicate |
| Delete | Delete selected keys |
| Ctrl+A | Select all |
| Space, Left, Right | Play/pause, step one frame back/forward |
| Ctrl+wheel, Shift+wheel, middle-drag | Zoom, scroll sideways, pan |

**Stop / closing the window puts the scene back** the way it was before the last preview, so a
previewed pose is not accidentally saved into your scene.

## Layout of the code

| File | What |
|---|---|
| `dopesheet_core.h` | Engine-free rules: frame snapping, timecode, zoom/scroll mapping, ruler ticks, easing presets (mirror of `Math::ease`), box select, **plans** for move / scale / paste |
| `editor/animation_dopesheet.*` | The timeline widget (draws, hit-tests, reports drags/shortcuts as signals; never edits the animation) |
| `editor/animation_studio_window.*` | The window; turns UI actions into undoable `Animation` edits |
| `editor/animation_studio_plugin.*` | Title-bar button + window creation |
| `register_types.*`, `SCsub`, `config.py` | Module plumbing (UI is compiled only into editor builds) |
| `tests_standalone/test_dopesheet_core.cpp` | Standalone tests of the core |

## Not covered (use Godot's own Animation panel)

* Bezier curve editing, audio and "play animation" tracks (keys of those tracks can be moved, copied,
  deleted and value-edited as text, but there is no curve/waveform UI).
* Skeleton bone tracks cannot be *keyed from the node's value* here (they can be moved and deleted).
* No onion skinning, no animation retargeting, no rename/delete of whole animations.

## Verified / NOT verified (be honest about it)

Verified in the build sandbox:

* `dopesheet_core.h`: 887 checks pass under AddressSanitizer + UBSan
  (`g++ -std=c++17 -fsanitize=address,undefined -Wall -Wextra`).
* **Mutation check:** 18 deliberate bugs were injected one at a time (snap rounding, timecode off
  by one, wrong origin, tick threshold boundary, ease in-out half, swapped ease preset, box-select
  bounds/corners, missing clamp, missing snap, overwritten-key detection, scale pivot, collision
  drop, paste offset, track skip, clipboard base, end clamp) and the tests caught **18/18**.
  (One gap — the exact ruler-tick boundary — was found this way and a test was added.)
* Every `.cpp` here passes `g++ -fsyntax-only` against the real engine headers of this source tree
  (editor configuration, plus `register_types.cpp` with `TOOLS_ENABLED` off). The syntax checker was
  confirmed to catch a planted error.

**NOT verified (nothing here has been built with SCons or run):**

* The engine has not been linked; the window has never been shown. Layout, sizes, focus behaviour
  and how it looks are untested.
* Undo/redo ordering was reasoned from `UndoRedo`'s source (undo operations run in the order they
  are added) but never exercised.
* Preview/pose restore, playback polling and the node-value keying paths have never run against a
  real scene.
* The title-bar button placement on narrow windows is unchecked.
* Whether the non-modal `AcceptDialog` stays on top of / alongside the editor on every platform
  (embedded vs native windows) is unchecked.
