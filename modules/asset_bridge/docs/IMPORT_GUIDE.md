# Importing assets from Unity, Unreal and other tools

Press **Import Assets** in the editor title bar. A separate window opens (the editor stays usable).

1. **Source**: choose a Unity project folder (or any folder of assets), a `.unitypackage`, or a single
   file. The window lists every file it found with the *kind* it recognised, the *support level* and what
   *will happen* to it. Select a row to read the details and the advice for that file.
2. **Import into**: the folder inside your project that receives the files (default `imported`; leave it
   empty for the project root). The window refuses anything outside `res://`.
3. **Unity axes**: Unity is left-handed, the engine right-handed, so one axis has to be mirrored.
   *Mirror X* is the default, *Mirror Z* the other common choice, *Keep numbers* copies the numbers as
   they are. If an imported scene looks mirrored or its parts look turned against their models, import
   again with another option (tick **Overwrite existing files**).
4. **Import**. Files that already exist are skipped unless **Overwrite existing files** is ticked. A
   progress bar with a Cancel button runs, an `IMPORT_REPORT.md` is written into the import folder, and the
   FileSystem dock rescans.

Nothing is written outside the chosen folder, and nothing is deleted.

## What happens to each kind of file

| Kind | Support | What happens |
|---|---|---|
| glTF / GLB, FBX, OBJ (+MTL), COLLADA, images, audio | Native | Copied; the engine imports them as usual |
| STL, PLY, MagicaVoxel `.vox` | Native | Copied; imported by the `extra_formats` module (see its README) |
| Blender `.blend` | Needs tool | Copied; imports only if Blender is installed and set in Editor Settings. Otherwise export glTF from Blender (`exporters/blender_export_for_voxel_engine.py` can do it, untested) |
| Unity `.prefab`, `.unity` | Converted | Written as `.tscn` (see below) |
| Unity `.mat` | Converted | Written as a `StandardMaterial3D` `.tres` |
| Unity `.meta` | Read | Only used to find each asset's GUID so references resolve; not imported |
| Unity `.unitypackage` | Converted | Read in memory (never unpacked to disk first); its files are handled like the rows above |
| Unity animation clips, animator controllers, ScriptableObjects, other YAML assets | Not supported | Listed in the report. Re-create animations with the Animation Studio or export them from Unity as FBX/glTF |
| Unity binary-serialised assets, AssetBundles | Inspect only | Listed. In Unity set *Asset Serialization = Force Text* and export again |
| C# scripts | Not supported | Listed, so you can port the logic by hand |
| Unreal `.uasset`, `.umap`, `.uexp/.ubulk`, `.pak`, `.utoc/.ucas` | Inspect only | The header is read (engine version, asset class) and described. **Nothing from Unreal is converted** (see below) |
| USD, 3DS, Maya, Max, Cinema 4D, SketchUp | Not supported | Detected and listed with advice on how to export |

### Unity scenes and prefabs

Converted: the hierarchy, names, active state, transforms (position, rotation, scale with the axis
mirror applied), built-in primitives (cube, sphere, capsule, cylinder, plane, quad), meshes that come from
an imported model file (the model is instanced as a whole), lights (directional, spot, point; spot angle
halved, range, colour, intensity, shadows), cameras (field of view, orthographic size, clip planes),
materials (see next paragraph), nested prefab instances.

Materials (Standard, URP Lit, HDRP Lit): albedo colour and texture, metallic, smoothness (to roughness),
normal map and scale, occlusion, emission, alpha mode (opaque / cutout / transparent), culling, tiling.
Custom or Shader Graph shaders: only the properties found by common names, with a warning.

**Not converted** (counted in the warnings of each file): C# scripts and `MonoBehaviour`s, colliders,
rigidbodies, animators and animation clips, audio sources, particle systems, terrain, UI (`RectTransform`
objects become plain 3D nodes), skinned meshes and blend shapes, reflection probes, light baking data.

Known limits: of a prefab instance's overrides only the transform of the object with the most overrides
is applied to the instance root (a heuristic; the warning says so); Unity's choice of one sub-mesh inside
a model file is not honoured and the whole model is instanced; materials assigned in Unity to an
instanced model are not applied to it (the model keeps its own import materials).

### Unreal

An `.uasset` or `.umap` that was cooked for a game cannot be turned back into an editable mesh or
texture by this tool, and the header reader is best-effort. The window shows what it could read and says how
to get the content out properly: export from the Unreal Editor (FBX or glTF for meshes, PNG for textures,
Datasmith for levels). `exporters/unreal_export_selected.py` is a starting point for that (untested).
Only handle content you own or are licensed to use.

## Using the converters without the window

`import_plan.h` is plain C++ with no engine dependency: `build_plan()` decides what happens to each file
and `convert_item()` produces the `.tres` / `.tscn` text. The tests in `tests_standalone/` show how to
call them.

## BlendKit

The BlendKit community asset browser (GPL-2.0, a separate add-on with its own downloader) is *not*
part of this module. See `misc/optional_addons/blendkit/README.md`.
