# VOXEL ENGINE - MADE BY ANTISPIRAL

A 2D/3D game engine and editor, built on [Godot Engine](https://godotengine.org) (MIT license).

## What is different from Godot

* **New identity**: name, logo, black glowing boot screen, window and file metadata.
* **Simple Mode** (on by default, Editor menu): hides advanced docks and trims the project manager
  labels so beginners are not overwhelmed. The Asset Store (free assets) stays visible.
* **Cutscene Studio**: separate editor screen with a CapCut-style timeline (`modules/cutscene`).
* **Modeling & painting**: Blender-style mesh operations, rounded/curved shapes, painting textures on
  models, export a model to a single HTML file (`modules/modeling`).
* **Voxel terrain** (`modules/voxel`) and a **game framework** (save system, event bus, object pool,
  slow-motion, console, stats - `modules/game_framework`).
* **Debugging & simulation tools** (`modules/sim_debug`): pause and frame-step a running game, slow motion,
  performance overlay (F3), editor Debugger graphs, input record/replay, and time-travel scrubbing of
  watched properties.
* **Animation Studio** (`modules/animation_studio`): the animation editor in its own pop-up window,
  opened from the **Animation** button in the title bar (the editor stays usable beside it).
* **Texture Studio** (`modules/texture_studio`): texture making and painting in its own pop-up window,
  opened from the **Textures** button in the title bar.
* **Import Assets** (`modules/asset_bridge`): a window that brings Unity projects, prefabs, scenes,
  materials and `.unitypackage` files into the project (converted to `.tscn` / `.tres`), copies the formats the
  engine already imports, and inspects Unreal packages. It does not run Unity or Unreal content.
* **STL, PLY and MagicaVoxel `.vox` import** (`modules/extra_formats`).

## Compatibility

`project.godot`, scene/resource formats, class names and the GDExtension API are intentionally kept
compatible with Godot 4.x, so Godot add-ons and tutorials keep working. Models: glTF/GLB, FBX, OBJ and
Collada import natively; STL, PLY and `.vox` through `modules/extra_formats`; `.blend` imports when Blender is
installed.

Assets from other engines: **Unity** text-serialised prefabs, scenes and materials (and `.unitypackage`) are
converted by **Import Assets**; this covers hierarchy, transforms, primitives, model references, lights,
cameras and materials, not scripts, colliders, animation or particles. **Unreal** `.uasset` / `.umap` files are
only inspected: cooked Unreal content cannot be turned back into editable assets, so export meshes and
textures from the Unreal Editor (FBX/glTF/PNG). The community asset browser **BlendKit** is not included; see
`misc/optional_addons/blendkit/README.md` for how to add it to a project.

## Building

The Godot build instructions apply (`scons platform=linuxbsd target=editor`, Python 3 + SCons +
a C++ compiler). The result is `bin/voxel.*`. A GitHub Actions workflow is included in
`.github/workflows/voxel_build.yml` so you can build without a PC. Building the engine inside Termux
on Android is not practical.

**Status:** the code in this repository was checked for compile errors against the engine headers
and the engine-independent algorithms have standalone tests (several also mutation-tested; each module's
README says exactly what), but a full engine build and an interactive run have not been done yet. Expect to
fix compile/link or UI issues on the first build. The development tooling for the syntax checks and
mutation tests is in `misc/voxel/`.

## License

MIT. Copyright (c) 2026-present ANTISPIRAL (VOXEL ENGINE additions and modifications), and Godot
Engine's original copyright holders (see `LICENSE.txt`, `COPYRIGHT.txt`, `AUTHORS.md`). The Godot
logo is not part of VOXEL ENGINE; the VOXEL ENGINE logo and splash are (c) 2026 ANTISPIRAL.
