# Texture Studio (VOXEL ENGINE, made by ANTISPIRAL)

A stand-alone texture and pixel-art painting window. It is **not a dock**: press **Textures** in the
editor title bar and a separate, non-modal window opens on top of the editor (the Scene tree and 3D
viewport stay usable while it is open). Close it with the Close button.

It was made for Minecraft-style skins, block and item textures and seamless tiles, but works for any
texture up to 4096 x 4096.

## How to use it

1. Press **Textures** in the title bar. A 64 x 64 canvas is ready (File > New has presets: Minecraft
   skin 64x64 and legacy 64x32, block/item 16x16 and 32x32, squares from 8 to 2048).
2. Pick a tool, a colour (or one of the 16 swatches) and paint. Zoom with the mouse wheel, pan with
   the middle mouse button or Space + drag.
3. **File > Save PNG** writes a PNG anywhere. **Use on Selected Node** (title row, or File menu) puts the
   texture on the node selected in the Scene tree.

| Tool (key) | Does |
|---|---|
| Brush (B) | Paint. Right mouse button erases. Pixel-art brush (hard square, no gaps) or soft round brush |
| Eraser (E) | Erase to transparent |
| Fill (G) | Flood fill with tolerance, contiguous or whole layer |
| Picker (I) | Pick a colour from the picture; Alt picks from the active layer only |
| Line (L), Rectangle (R), Ellipse (O) | Drag to draw, outline or filled, with thickness. Right mouse button erases |

Other keys: `[` / `]` brush size, Ctrl+Z undo, Ctrl+Y or Ctrl+Shift+Z redo, F fit, 1 actual size, Esc cancels
a stroke in progress.

* **Symmetry:** mirror left/right, up/down, both, or radial (2-16 copies). Guides are drawn on the canvas.
  Works with every tool, fills included.
* **Tiling:** "Paint wraps around the edges" makes strokes, shapes and fills continue on the opposite edge;
  "Show 3 x 3 tiles" previews the tiling.
* **Layers:** add, copy, delete, merge down, move, hide, name, opacity, blend mode (Normal, Multiply,
  Screen, Overlay, Add). Layer opacity is previewed live while dragging the slider and is one undo step.
* **Adjust:** invert, grayscale, brightness/contrast and hue/saturation (live preview, Apply / Cancel).
* **Image:** resize (nearest neighbour), rotate, flip.
* **Undo/redo:** every drag, fill, shape, adjustment, layer change and canvas change is one step.
  History keeps the changed rectangle of each step, not whole pictures (200 steps / 256 MB cap).

**Use on Selected Node** supports `MeshInstance3D` (albedo of surface 0, as a new or copied
`StandardMaterial3D` with nearest filtering), `Sprite2D`, `Sprite3D` and `TextureRect`. It is one undoable
editor action. The texture is **embedded in the scene** as a snapshot; apply again after painting more, or
save a PNG and use that file if you want a real asset.

## Layout of the code

| File | What |
|---|---|
| `texture_core.h` | Engine-free painting engine: layers, blending, brushes, symmetry, wrapping, flood fill, shapes, adjustments, transforms, undo/redo |
| `editor/texture_canvas.*` | The picture widget (checkerboard, zoom/pan, grid, symmetry guides, tiling preview, brush cursor). A view: it never edits the document |
| `editor/texture_studio_window.*` | The window; turns UI actions into calls on the document |
| `editor/texture_studio_plugin.*` | Title-bar button + window creation |
| `register_types.*`, `SCsub`, `config.py` | Module plumbing (UI is compiled only into editor builds) |
| `tests_standalone/test_texture_core.cpp` | Standalone tests of the core |

## Not covered

* No selection / move / copy-paste of regions, no text, no gradient, no curves or palette files.
* No animation frames or sprite sheets; no 16-bit or HDR images; only RGBA8.
* The pixel-art brush is square only. The cursor shows one brush, not its symmetric copies.
* Only the first surface of a mesh is targeted; other surfaces need the normal inspector.
* The canvas re-uploads the whole texture when it changes. That is fine up to about 1024 x 1024; larger
  canvases may feel slower while painting.

## Verified / NOT verified (be honest about it)

Verified in the build sandbox:

* `texture_core.h`: 1787 checks pass under AddressSanitizer + UBSan
  (`g++ -std=c++17 -fsanitize=address,undefined -Wall -Wextra`). This includes exact pixel values for
  blending, brushes, symmetry, wrapping, fills, shapes, adjustments and transforms; byte-exact
  undo/redo round trips including a 400-operation random mix of every edit kind; and replays of the
  exact call sequences the window uses for shape drags, adjust-dialog previews, layer-opacity drags and
  brush strokes.
* **Mutation check:** 39 deliberate bugs were injected one at a time (mirror index, blend formulas,
  fill tolerance / wrapping / global mode, floor and wrap arithmetic, stamp wrapping, undo and redo of
  pixels / properties / structure, flip, rotate, resize sampling, brightness, grayscale, hue-saturation,
  redo-stack clearing, history caps, radial count, pixel-brush size, hardness, mask wrapping, Bresenham
  tie-break, ellipse outline, transparent-pixel matching, revert / cancel / begin / end edit rules) and
  the tests caught **39/39**. The first run caught 25/31 of the original set; the six survivors were real
  gaps in the tests and were closed with new tests, then the set was extended and re-run.
* Every `.cpp` here passes `g++ -fsyntax-only` against the real engine headers of this source tree
  (editor configuration, plus `register_types.cpp` with `TOOLS_ENABLED` off). The syntax checker was
  confirmed to catch a planted error in each file. Several API mistakes were found and fixed this way
  (name clash between the core's `Color` and the engine's, `Rect2::end`, cursor-shape API name).

**NOT verified (nothing here has been built with SCons or run):**

* The engine has not been linked; the window has never been shown. Layout, sizes, focus behaviour,
  how it looks and how it feels while painting are untested.
* Mouse and keyboard handling of the canvas (zoom around the cursor, panning, Space-drag, tool keys,
  focus grabbed when the pointer enters) has never received a real event.
* Whether `ImageTexture::update` from a changing buffer shows correctly, and the performance of
  repainting on large canvases, are unchecked.
* `Use on Selected Node`, the file dialogs, PNG save and image open run against the real editor APIs
  only by compile check. Opening unusual image formats is untested.
* Title-bar button placement on narrow windows and the non-modal dialog behaviour on every platform
  (embedded vs native windows) are unchecked.
