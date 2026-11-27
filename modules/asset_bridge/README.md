# Asset Bridge (VOXEL ENGINE, made by ANTISPIRAL)

Brings assets made for other engines into a project, with a clear statement of what each file
becomes. The user-facing description is in [`docs/IMPORT_GUIDE.md`](docs/IMPORT_GUIDE.md); this file is
for whoever builds or changes the module.

**What it really does (and does not):** it converts Unity text-serialised prefabs, scenes and materials
(and the `.unitypackage` that carries them) into `.tscn` / `.tres` files, copies formats the engine
already imports, and *inspects* Unreal packages. It does **not** run Unity or Unreal content, scripts or
shaders, and it does **not** convert cooked Unreal assets. "Unreal engine assets" are supported only
in the sense of: the header is read and described, and the window says how to export the asset from
the Unreal Editor.

## Code map

| File | What | Engine-free |
|---|---|---|
| `asset_sniffer.h` | Format detection from name + first/last bytes (37 formats), support level, advice text | yes |
| `unity_yaml.h` | Reader for Unity's multi-document YAML (`--- !u!<class> &<id>`), flow maps, block lists, `stripped` | yes |
| `unity_types.h` | Vectors/quaternions, Unity->engine axis conversion (left-handed to right-handed) | yes |
| `unity_material_core.h` | `.mat` -> `MaterialDesc` (Standard / URP Lit / HDRP Lit, alpha modes, textures by GUID) | yes |
| `unity_scene_core.h` | `.prefab` / `.unity` -> node tree (transforms, primitives, meshes, lights, cameras, prefab instances) | yes |
| `godot_text_writer.h` | `MaterialDesc` / node tree -> `.tres` / `.tscn` text | yes |
| `unitypackage_core.h` | Safe reader for `.unitypackage` (gzip'd tar; path/size/entry limits) | yes (gunzip is passed in) |
| `unreal_package_core.h` | Best-effort `.uasset` / `.umap` header inspection | yes |
| `import_plan.h` | Decides what happens to each file; GUID -> `res://` map; name collisions; runs conversions | yes |
| `editor/import_hub_window.*` | The window: scanning, listing, import, report | no |
| `editor/import_hub_plugin.*` | Title-bar **Import Assets** button | no |
| `register_types.*`, `SCsub`, `config.py` | Module plumbing; the UI is compiled only into editor builds | no |
| `exporters/` | Helper scripts to run inside Blender / Unity / Unreal (all **untested**) | - |
| `tests_standalone/` | Standalone tests; the build line is at the top of each file | - |

The engine-free headers are included only by `editor/` and by the tests, so the same code that the tests
exercise is the code that ships.

## Safety properties (tested)

* `.unitypackage`: size, entry-count and per-file limits; path traversal, absolute and drive-letter
  paths, control characters and duplicate names are rejected or renamed; special tar records are skipped.
* Unreal and Unity inputs are parsed with bounds checks everywhere and run under sanitizers with
  truncation and random corruption tests.
* The window refuses targets outside `res://`, never overwrites unless asked, never deletes.

## Verification status

Verified here (no engine build, no editor run):

| Part | Standalone checks | Mutation check (deliberate bugs caught / tried) |
|---|---|---|
| `asset_sniffer.h` | 971 | 44 / 44 |
| `unity_yaml.h` | 129 | 21 / 21 |
| Unity material + scene + writer | 3363 | 132 / 132 |
| `unitypackage_core.h` | 1562 | 47 / 47 |
| `unreal_package_core.h` | 6721 | 30 / 30 |
| `import_plan.h` | 161 | 78 / 78 |

(Counts are from the last runs of the standalone programs built with AddressSanitizer and UBSan.)
The editor files (`editor/*.cpp`, `register_types.cpp`) were syntax-checked against the engine's real
headers, in editor and non-editor configuration, with a deliberately planted error to confirm the check
can fail. They have **not** been linked into a binary or run.

**Not verified - read this before trusting the output:**

* No generated `.tscn` / `.tres` has been loaded by a real engine. The text format was written from the
  engine's own serialisation code; the exact-output tests only prove the writer does what its author meant.
* No real Unity project or `.unitypackage` made by Unity was available. The test packages come from an
  independent Python tar writer; the Unity YAML samples were written by hand from the format as I know it.
* The Unity axis choice (*Mirror X* by default) and the extra 180-degree turn for lights and cameras are
  reasoned from Unity's and the engine's conventions, not checked against how the engine's FBX importer
  orients a model. That is why the window offers three choices.
* The Unreal header layout is written from knowledge of the format, **never checked against a real
  `.uasset`**; tests use synthetic packages. Treat its output as a hint.
* Prefab-instance overrides: heuristic (see the guide). Model sub-mesh choice: not honoured.
* Scripts, colliders, rigidbodies, animators, audio, particles, terrain, UI, skinned meshes: not converted.
* The helper scripts in `exporters/` have never been run.

## Building

Nothing special: the module is picked up by SCons from `modules/asset_bridge`. Disable it with
`module_asset_bridge_enabled=no`. Standalone tests (from this folder, example):

    g++ -std=c++17 -fsanitize=address,undefined -Wall -Wextra -DHAVE_ZLIB -I. -Itests_standalone \
        tests_standalone/test_import_plan.cpp -o t_plan -lz && ./t_plan

`test_unitypackage.cpp` needs zlib (`-DHAVE_ZLIB -lz`); `tests_standalone/gen_fixture.py` regenerates its
fixture. The syntax-check and mutation tooling used during development is in `misc/voxel/`.
