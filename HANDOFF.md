# VOXEL ENGINE - handoff to the next Claude

Updated 2026-11-26 (second pass, see section 3b). This replaces the earlier handoff note. Read it before touching anything.
**Update 2026-11-28: the engine has now been built once.** The owner pushed the tree to GitHub (`Yooboee69/Engine`, public) and
the workflow `VOXEL ENGINE build` run #1 (commit `a81fd2c`) finished **Success in 26 m 41 s**, with artifacts `voxel-editor-linux`
(79.3 MB zipped) and `voxel-build-log` (seen on the owner's screenshots; the log itself has not been read by a Claude).
That is a Linux editor build only.
**Update 2026-11-28 (later): the engine has now been RUN once.** Run #2 (commit `8a4f9bd`, "Add headless smoke test and build cache")
finished **Success**: `linux-editor` 24 m 42 s, `smoke` 1 m 11 s. The owner pasted the log lines: `SMOKE: RESULT PASS (48 checks, 0 failed)`
(version `4.8-beta (custom_build)`, all 20 classes and 4 singletons registered, STL / PLY / VOX import to the predicted triangle
counts 12 / 2 / 104, bounds and vertex colours) and `SMOKE-UI: RESULT PASS` (Animation, Textures, Import Assets windows open, close,
reopen). Honest limits: the expected values come from the same importer code compiled standalone, so this proves the module is wired
into the editor, not that the importers match real files; it checks nothing about appearance. **One real finding:** ImportHubWindow
opened at 761 x 5038 px. Cause (reasoned, not yet re-measured): wrapping labels without a minimum width. Fixed in patch 4
(`import_hub_window.cpp`: minimum width 480 on `intro` and `summary_label`) plus a size check in `plugin.gd` (fails if a window is
taller than 1600 px). Patch 4 has not been built yet (pushed as commit `483f8f2`, result unknown). Patch 5 adds `.github/workflows/voxel_templates.yml`
(manual only: Linux `template_release` and Android `template_release` arm64 + `gradlew generateGodotTemplates`); YAML parsed locally,
never run. Run #3 (patch 4) was green in 3m 5s (build cache works) and ImportHubWindow now opens at 761 x 646.
**Second real finding (from the same log): `Attempt to connect nonexistent signal 'confirmed'` on `ImportHubWindow`.** None of the
14 editor classes (windows, launch buttons, plugins, dopesheet, canvas, cutscene dock / timeline view) were registered with ClassDB,
so signals inherited from the parent could not be connected by name. Patch 6 registers them with `GDREGISTER_INTERNAL_CLASS` in
the four `register_types.cpp` files (animation_studio, texture_studio, asset_bridge, cutscene), makes the smoke test check
`ClassDB.class_exists` for all 14, and makes `run_smoke.sh` fail on any `nonexistent signal` line. `check_all.sh` passes; patch 6
itself has not been built. Run #5 (patch 6) was green: 14 editor classes registered, no `nonexistent signal`. Remaining log lines: the `XML failed validation against
built-in DTD` warnings come from the Wayland scanner during the upstream build (not our code, harmless); `Attempting to access theme
items too early in TextureStudioWindow` was real (constructor called `_rebuild_layers()` before the window had a theme) and is fixed in
patch 7 (`texture_studio_window.cpp`, the list is filled by `NOTIFICATION_ENTER_TREE`), not yet built. Run #6 (patch 7) green. Templates run #1: `linux-template` green (artifact `voxel-template-linux`); `android-template` compiled
arm64 fine but `gradlew generateGodotTemplates` failed with exit 126 (`gradlew` not executable) - fixed in patch 8 with
`chmod +x gradlew`, not yet re-run. Templates run #2 (commit `59d88bf`) green in 2m 49s (artifact list not yet seen). Patch 9 adds an optional `android-editor` job to
`voxel_templates.yml` (tick `android_editor` in Run workflow; arm64, `production=yes`, `gradlew generateGodotEditor`; never run; signing of
the resulting APK untested). Templates run #2 artifacts seen: `voxel-template-linux`, `voxel-template-android`. Android editor run (#3): the only compile errors were
`std::llabs` not found in `texture_studio/texture_core.h` (Android libc++ does not declare it without `<cstdlib>`; Linux libstdc++ did) -
fixed in patch 10 (`std::abs` on `long long`, `#include <cstdlib>`); the rest of the editor compile, the link and the Gradle package step are
still unknown. No libc++ on the sandbox, so Android-only portability problems can only be found by that job. Android editor run #4 (patch 10 + `android_editor=true`) green in 5m 20s: artifact `voxel-editor-android` holds
`android_editor-android-debug.apk` (151 MB, id `org.godotengine.editor.v4.debug`) and `.aab` (71 MB). Owner installed it from Download; it was
labelled "Godot Engine 4 (debug)" because `platform/android/java/editor/build.gradle` still had `editorAppName: "Godot Engine 4"` - changed to
"VOXEL ENGINE" in patch 11 (label only; launcher icon `themed_icon` / Godot logo, the application id, the play-window strings and
the export-template app name are still Godot's). `WARN_PRINT_ONCE` hides repeats,
so other windows could still hide the same warning behind the first one. Next: read the templates run,
then the Android editor.

**First thing to run:** `misc/voxel/check_all.sh` (about 3.5 minutes, g++ + python3 only). It repeats every check that is
possible without an engine build and tells you at once if something you changed broke one.

You are continuing **VOXEL ENGINE (MADE BY ANTISPIRAL)**, a rebranded fork of Godot 4.8-beta (master).
Owner: **Anti Spiral**, a Minecraft shader/addon developer who works mostly in **Termux on Android**.

## 0. Rules that apply to everything

* Keep Godot's MIT attribution (`LICENSE.txt`, `COPYRIGHT.txt`, `AUTHORS.md`). New code is MIT, (c) ANTISPIRAL.
* Keep `project.godot`, scene/resource formats, class names and the GDExtension API compatible with Godot 4.
* **Be honest about what was verified.** After each piece of work say exactly what was compiled, tested and
  run, and what was not. Everything below is written that way; keep it that way.
* Pure logic goes in engine-free headers with standalone tests (`tests_standalone/`). Prove a test can fail
  by breaking the code on purpose (mutation check, tooling in `misc/voxel/`).
* The owner is on the **free plan**: no pip/npm installs, the sandbox shell usually has no network, no
  browser control. Building the engine on Termux is not practical; the build happens on GitHub Actions.

## 1. How the source arrives

The full source is delivered as five zips (`VOXEL_ENGINE_part1of5.zip` ... `part5of5.zip`). Extract all five
into one empty folder; paths start at the engine root (`SConstruct`, `core/`, `modules/` ...), there is no
top-level folder, and there is no `.git`. Python `__pycache__` folders were left out on purpose.
A small patch zip (`VOXEL_ENGINE_handoff_patch.zip`: this file, a corrected `README.md`, a fixed CI workflow
and two tooling notes) may need to be extracted over it afterwards.

## 2. What exists

| Module (`modules/`) | What | Runtime-tested? |
|---|---|---|
| `voxel` | voxel terrain | no |
| `game_framework` | save system, event bus, object pool, time manager, attribute set, debug console (no UI) | no |
| `modeling` | mesh operations (subdivision, extrude, inset, bend, twist ...), texture-paint API, single-file HTML/WebGL model export. **Scripting API only, no editor UI** | no (the HTML viewer was rendered once in headless Chromium) |
| `cutscene` | Cutscene Studio dock, CapCut-style timeline compiling to an `Animation` | no |
| `sim_debug` | pause / step / slow-mo, F3 performance overlay, Monitors graphs, input record/replay, rewind scrubbing | no |
| `animation_studio` | **new**: separate pop-up window (title-bar button **Animation**) that keys and arranges `Animation` resources of an `AnimationPlayer` on a dope sheet | no |
| `texture_studio` | **new**: separate pop-up window (title-bar button **Textures**) for pixel-art / skin / tile painting with layers, symmetry, wrap-around tiling, fills, shapes, adjustments, undo | no |
| `asset_bridge` | **new**: **Import Assets** window. Converts Unity text-serialised prefabs, scenes, materials and `.unitypackage` to `.tscn`/`.tres`; copies formats the engine already imports; *inspects* Unreal packages; detects 37 formats and says what to do with each | no |
| `extra_formats` | **new**: STL, PLY and MagicaVoxel `.vox` importers (editor scene-format importer) | no |

Also: branding (black glowing splash, logo, Simple Mode, Asset Store kept visible), CI workflow
`.github/workflows/voxel_build.yml`, optional-add-on note `misc/optional_addons/blendkit/` (see 6), dev tooling
`misc/voxel/`. Each module has a `README.md` with its own verified / not-verified list; `modules/asset_bridge/docs/IMPORT_GUIDE.md`
is the user-facing import guide.

What the user asked for this round, and where it stands:

| Request | Status |
|---|---|
| Animation UI as a separate window opened by a button | code written, compiles against engine headers, **never shown** |
| Texture-making UI as a separate window opened by a button | same |
| "Run Unity assets, Unreal Engine assets and many more" | Unity: **converted** (a subset, see 5). Unreal: **inspect only**; nothing from Unreal runs or converts. More: STL/PLY/VOX imported; 3DS, Maya, Max, Cinema 4D, SketchUp, USD are only detected with export advice. **Nothing executes Unity or Unreal scripts, shaders or game logic.** |
| Add the BlendKit Godot add-on | **not bundled**, documented only (GPL-2.0 project that ships seven prebuilt executables I did not analyse, plus a trademarked logo) |

## 3. What was verified (all without an engine build)

Standalone tests under AddressSanitizer + UBSan, last full run, all passing:

| Part | Checks | Mutation check (bugs caught / tried) |
|---|---|---|
| animation_studio `dopesheet_core.h` | 887 | 18 / 18 |
| texture_studio `texture_core.h` | 1,787 | 39 / 39 |
| asset_bridge `asset_sniffer.h` | 971 | 44 / 44 |
| `unity_yaml.h` | 129 | 21 / 21 |
| Unity material + scene + text writer | 3,363 | 132 / 132 |
| `unitypackage_core.h` | 1,562 (1,529 without zlib) | 47 / 47 |
| `unreal_package_core.h` | 6,721 | 30 / 30 |
| `import_plan.h` | 161 | 78 / 78 |
| extra_formats STL / PLY / helpers | 13,883 | 167 / 168 |
| extra_formats VOX parser + mesher | 11,454 | 92 / 102 |
| extra_formats whole pipeline | 54 | (covered by the two rows above) |

The 11 surviving extra_formats mutants were judged *equivalent* (cannot change any result; my reading of the
code, not a proof): a redundant exponent limit, "is it negative" checks duplicated by the unsigned compare next
to them, count-vs-remaining-bytes pre-checks, an identity reset the decoder makes unnecessary, and a bounds test
on neighbour cells. They are listed in `modules/extra_formats/README.md`. Mutation checks only prove that
*those* bugs are noticed.

Also verified: every module `.cpp` (including `editor/*.cpp` and `register_types.cpp`) passes
`g++ -fsyntax-only` against the engine's real headers, in editor configuration and, for `register_types.cpp`,
with `TOOLS_ENABLED` off; the checker was shown to fail on a planted error. All 17 standalone test programs of the
repo compile and pass with the (fixed) loop that is now in the CI workflow. Older modules were verified as in the
earlier handoff (syntax-checked, standalone tests, doc XML validated against `doc/class.xsd`).

## 3b. Second pass, 2026-11-26 (what changed, what was checked)

This pass had the same sandbox limits as before: no SCons, no network for the shell, free plan. **The engine was still not
built or run.** Step 1 of section 5 (real build) is still the first thing to do and still needs the owner to push to GitHub.

Found and fixed:
* **`main/main.cpp` (editor splash line, `setup_boot_logo`) did not compile**: `Image(boot_splash_editor_png)` lacks the
  size argument the engine's `Image(const uint8_t*, int)` requires. This would have failed the first CI build. It was
  missed because the earlier syntax checks covered only the new modules, not the engine files edited for the rebrand /
  Simple Mode. Fixed (`sizeof(...)` added); `main.cpp` now syntax-checks in editor and template configuration.
* `EditorSceneFormatImporterExtraMesh` had no class documentation: `modules/extra_formats/doc_classes/EditorSceneFormatImporterExtraMesh.xml`
  added (validated with `xmllint` against `doc/class.xsd`) and listed in that module's `config.py`. Not yet loaded by `--doctool`.
* `.github/workflows/voxel_build.yml`: the standalone tests now run **before** the engine build, the build uses
  `scons -k` (keep going: one run reports all compile errors, not only the first few) and `build.log` is uploaded even
  when the build fails. The test loop was extracted from the YAML and run locally exactly as written: all 17 tests pass.
  The workflow itself has never run on GitHub.

New tooling (all in `misc/voxel/`, see its README): `check_all.sh`, `linkcheck.py`, and `gen_check_headers.py` now also
generates authors/donors/license, splash/app-icon, certs and interface-dump (stand-in data, see README), profiling,
module-registration and doc-class-path headers, so `main.cpp`, `editor_settings.cpp`, `editor_about.cpp` and others can
be syntax-checked.

Checked this pass (syntax / link-level only, nothing run in the engine):

| What | Result |
|---|---|
| 17 standalone tests, ASan + UBSan | all pass, same check counts as the table in section 3 |
| every module `.cpp`, syntax: editor (42 files incl. generated registration), template_debug (30), template_release (30) | all OK |
| engine files touched by rebrand / Simple Mode (37 `.cpp`) | 34 OK, 3 skipped here (2x Metal need Apple headers, Vulkan driver needs the Vulkan header path; the Vulkan file was OK when checked once with `-Ithirdparty/vulkan/include`) |
| module sources compiled to objects (41 files) and linked-as-far-as-possible with `nm` | 0 declared-but-undefined symbols in module classes, 0 duplicate strong symbols, 0 global type names clashing with engine types; the check was shown to catch each of those three defects when planted on purpose |
| generated `register_module_types.gen.cpp` for the 9 modules (3 configurations) | OK: the `initialize_<name>_module` names match |
| `config.py` of the 9 modules loaded and run; doc classes vs `GDREGISTER_CLASS` vs XML files | consistent |

Read-only findings (by reading engine and module code; **not** run):
* Simple Mode (`editor_node.cpp`, `_feature_profile_changed`) only enables/disables docks. It does not touch title-bar
  controls, so the **Animation / Textures / Import Assets** buttons should stay visible in Simple Mode. Unconfirmed on screen.
* The three studio windows call `set_exclusive(false)` (the base `AcceptDialog` is modal by default), so they should
  not block the editor. The base class also disables minimize and maximize; the windows do not re-enable them.
* The importer's registration and `get_extensions` / `get_import_options` / `import_scene` follow the engine's own glTF
  importer pattern. Every string-named custom signal in the studio windows has the same argument count as the method connected to it.
* `main/splash_editor.png` was viewed: 800x600, black, glowing "VOXEL ENGINE" and "MADE BY ANTISPIRAL", logo tile above.
  `splash.png` has the same byte size; I did not view it. I did not have the owner's original logo to compare the tile against.
* Linux output name is `bin/voxel.linuxbsd.editor.x86_64` (`platform/linuxbsd/SCsub`), matching the workflow's artifact path.
* **Upstream Godot CI still fires on every push.** `.github/workflows/runner.yml` is `on: [push, pull_request, ...]` and runs
  the whole upstream matrix (static checks, Android, iOS, macOS, Windows, Web, Linux sanitizers) next to `voxel_build.yml`.
  On a private repository that spends the free monthly minutes fast (macOS counts 10x) and several jobs need upstream
  secrets. I tried to make it manual-only but the edit was refused by the sandbox's permission check and I left the file
  alone: this is the owner's decision. Options: (a) before the first push, create the repository variable
  `DISABLE_GODOT_CI` = `true` (Settings > Secrets and variables > Actions > Variables); `runner.yml` checks it on its first
  job and the other jobs depend on that one, so they should be skipped (not seen running); or (b) change the first
  `on:` line of `runner.yml` to `on: [workflow_dispatch]`; or (c) delete the upstream workflows.

Added later (2026-11-28), not yet run anywhere: `misc/voxel/smoke/` and the `smoke` job in `voxel_build.yml`. It starts the built
editor with `--headless` and checks: the 20 module classes and 4 singletons are registered; tiny STL / PLY / VOX files (written by
`make_test_assets.py` from the format descriptions) import through the real editor importer and give the triangle count, bounds and
vertex colours that the engine-free pipeline predicts (`expected_gen.cpp`); the **Animation / Textures / Import Assets** buttons exist in
the editor and each window opens, closes and reopens (`addons/voxel_smoke/plugin.gd`). The plumbing (asset generator, expected
values, runner script) was run locally against a fake binary and correctly reported FAILED; the two GDScript files were never parsed by
Godot. Expect to fix them on the first real run. It checks windows exist and are visible, not how they look.
The build job now also uses an SCons build cache (`cache_path`, `actions/cache`), which is untested: if it misbehaves, delete the
cache steps and the `cache_path=...` argument.

Still not verified: everything listed in section 4 except that the build compiles and links (no run, no UI seen, no real input files).

## 4. What has NOT been done (highest priority first)

1. **The engine has been built once (Linux editor, GitHub Actions run #1, success) but has never been run.** Nothing
   has ever been executed inside the engine. Windows, macOS, Android and template builds have not been tried.
2. **No UI has ever been seen**: the three new windows and their title-bar buttons, Cutscene Studio, Simple Mode
   (does it hide the new buttons?), splash, project-manager text, overlay, hotkeys. Layout, sizes, focus, painting
   feel, the non-modal dialog behaviour (embedded vs native window) and button placement on narrow windows are
   all untested.
3. **No generated `.tscn` / `.tres` has been loaded by a real engine.** The text writer was written from the
   engine's own serialisation code; the tests only prove the writer does what its author meant.
4. **No real-world input files.** There was no Unity project or Unity-made `.unitypackage`, no real `.uasset`,
   no `.vox` written by MagicaVoxel, no STL/PLY from real software, and BlendKit was never run. All test inputs come
   from hand-written builders that follow the same understanding as the readers, so a shared misreading is invisible.
5. **The import options and re-import of STL/PLY/VOX in the Import dock, the `EditorSceneFormatImporter`
   registration (`EditorNode::add_init_callback`), `ImporterMesh` usage and vertex-colour material have never run.**
6. **The helper scripts in `modules/asset_bridge/exporters/` have never been run** (Python only `py_compile`d;
   the Unity C# menu script was never compiled).
7. **No tests in the engine's own `tests/` (doctest) for any new module, and little documentation XML for new
   classes** (only `EditorSceneFormatImporterExtraMesh` is documented since the second pass; `asset_bridge`,
   `animation_studio`, `texture_studio` register no scripting classes). `--doctool` may still warn about missing docs.
8. No performance or memory measurements (large VOX scenes, 4096x4096 texture canvases, big `.unitypackage`s).
9. Nothing tested on Android. CI builds only the Linux editor.
10. No line-by-line review of the UI `.cpp` files by anyone but their author. Parts of the code were first drafted
    by helper agents and then hardened through tests, mutation checks and syntax checks; that is the extent of it.
11. Mistakes found at the end and already fixed in the patch zip: the CI test loop could not compile the new
    modules' tests (and would have skipped them silently); README gave wrong button names. Treat the earlier
    `README.md` and workflow in the five parts as superseded by the patch.

### Known gaps in what was built

* **Unity**: not converted: C# scripts / `MonoBehaviour`s, colliders, rigidbodies, animator controllers and animation
  clips, audio sources, particles, terrain, UI (`RectTransform` becomes a plain 3D node), skinned meshes and blend
  shapes, reflection probes, ScriptableObjects. Prefab-instance overrides are a heuristic (only the transform of the
  object with most overrides is applied). Which sub-mesh of a model a `MeshFilter` uses is not honoured (the whole
  model is instanced); materials assigned to an instanced model are not applied. Binary-serialised assets and
  AssetBundles are only inspected.
* **Unreal**: header reader is best effort and **was never checked against a real `.uasset`**.
* **MagicaVoxel**: materials (glass, emissive...), layers, cameras, animation, model names are ignored. If a file
  has no palette a grey ramp is used (MagicaVoxel's default palette is not included). No greedy meshing (every
  visible face is a quad; scenes over 4,000,000 voxels are refused).
* **STL/PLY**: STL colour bits and names ignored; PLY UVs, edges and tristrips ignored; PLY point clouds refused.
* **Animation Studio**: no Bezier curve editing, no audio / play-animation track UI, bone tracks cannot be keyed from
  a node value, no onion skin, retargeting, or whole-animation rename/delete.
* **Texture Studio**: no selection/move/copy-paste of regions, text, gradients, palette files, sprite sheets or
  animation frames; RGBA8 only; square pixel brush only; only surface 0 of a mesh is targeted by "Use on Selected
  Node"; it paints a 2D image - **painting directly on the 3D model in the viewport is not built**.
* Everything the earlier handoff listed as requested-but-not-built is still not built (section 6).

## 5. What needs to be done (do these in order)

1. **Get a real build.** Push the tree to GitHub (the owner can do this; there is no `.git` in the zips), run the
   workflow (`workflow_dispatch`), and fix compile/link errors module by module. Ask the owner to paste the CI log.
   Spots most likely to need attention: module registration (`register_types.cpp` of the four new modules,
   `EditorPlugins::add_by_type`, `EditorNode::add_init_callback`), `ImporterMesh` / `ImporterMeshInstance3D` calls in
   `extra_formats/editor/extra_format_importer.cpp`, `AcceptDialog` / `add_control_to_container` use in the three
   `*_plugin.cpp` files, include paths, name clashes. `module_<name>_enabled=no` switches a module off if one blocks the rest.
2. **Smoke-test the editor**: start it, confirm the buttons **Animation**, **Textures**, **Import Assets** exist (also
   with Simple Mode on), open each window, close it, reopen it. Then: key a position on an `AnimationPlayer`,
   paint and "Use on Selected Node", import a folder, drop an STL / PLY / `.vox` file into a project and see that it
   appears with Scene import options.
3. **Obtain real files and compare** (if the sandbox allows GitHub, search for open-source samples; otherwise ask
   the owner to attach): a Unity project saved with *Force Text* and a `.unitypackage`; a cooked `.uasset`/`.umap`;
   `.vox` files made by MagicaVoxel (including rotated nodes); STL/PLY from Blender. Import the *same model* as FBX/glTF
   and as the converted/Unity route and compare orientation, handedness and scale. Check licences before using any sample.
4. **Look at the output**: faces not inside-out, colours right, no mirrored scenes, textures found after import,
   `.tscn` loads without errors (e.g. run the editor headless on a test project).
5. **Fix what that shows**, then re-run all standalone tests and the mutation checks, and add a test for every bug found.
6. Add doc XML for new classes and a few doctest tests under `tests/`; update the READMEs' "not verified" lists to match
   what has now been run.
7. Packaging (from the earlier handoff, still open): CI for Windows, macOS, Android editor + export templates with
   release artifacts; remove leftover "Godot" strings in editor/docs/translations (keep licence text); full icon set
   (.ico, .icns, Android, favicon); user manual and changelog.

### Where my guesses are most likely wrong (check these first when something looks off)

| Symptom | Likely cause | Where |
|---|---|---|
| STL/PLY/VOX looks inside-out | the engine's front faces are clockwise; the importers flip every triangle (normals are computed before the flip) | `extra_formats/mesh_data.h` `flip_winding`, `extra_import.h` |
| Unity scene mirrored, or parts turned against their models | axis choice (Mirror X is the default; Mirror Z and Keep numbers are options); lights and cameras get an extra 180-degree turn unless Mirror Z | `asset_bridge/unity_types.h`, `unity_scene_core.h` |
| VOX parts rotated wrong / misplaced | rotation-byte decoding (bits 0-1 and 2-3 = columns of rows 0 and 1, bits 4/5/6 = signs; identity = 4); a model is centred at `floor(size/2)` | `extra_formats/vox_parser.h` `decode_vox_rotation`, `vox_mesher.h` |
| VOX colours off by one | palette entry `k` in the file is colour index `k+1` (entry 255 wraps to 0) | `vox_parser.h` RGBA chunk |
| Generated `.tscn`/`.tres` will not load | text-format header, ext_resource / sub_resource syntax | `asset_bridge/godot_text_writer.h` |
| Textures not found after Unity import | GUID -> `res://` map built from `.meta` files; target path built from `plan.root` | `import_plan.h`, `editor/import_hub_window.cpp` `_target_path` |
| Unreal output looks wrong | header layout written from memory, synthetic tests only | `unreal_package_core.h` |
| Undo/redo odd in Animation Studio | operation order reasoned from `UndoRedo` source, never run | `animation_studio/editor/animation_studio_window.cpp` |
| Roughness / metallic / emission off | roughness = 1 - smoothness; alpha modes; URP/HDRP property names | `unity_material_core.h` |

## 6. What can be done (backlog, no particular order)

**Assets and formats ("many more")**
* Unity: animation clips -> `Animation`, colliders -> `CollisionShape3D`, rigidbodies, audio sources, skinned meshes,
  ScriptableObjects -> `Resource`, prefab variants, honour sub-mesh choice and per-instance materials, Shader Graph
  mapping.
* Unreal: a real `.uasset` parser for uncooked/simple assets, Datasmith / USD route, better export scripts.
* New importers: USD/USDZ, 3MF, X3D, Alembic, `.vox` export, greedy meshing and materials for `.vox`, MagicaVoxel's
  default palette, STL/PLY extras (colours, UVs).
* An in-editor browser for **free assets** like Unity's store: write own code against CC0 sources (Poly Haven,
  ambientCG, Kenney) with in-editor browse/download. This avoids the BlendKit problems below.
* BlendKit: the add-on (GPL-2.0, source github.com/BlenderKit/bk_godot per its `plugin.gd`) ships seven opaque client
  executables, talks to blendkit.com, has a trademarked logo and no Android build, so it was documented, not
  bundled (`misc/optional_addons/blendkit/README.md`). Bundling it is a licensing decision for the owner, and the
  add-on was never run against this engine.

**Editors**
* Animation Studio: Bezier editing, audio/method tracks, bone keying, onion skin, retargeting, animation management.
* Texture Studio: selections, text, gradients, palettes, sprite sheets, non-square brushes, **paint on the 3D model
  in the viewport**, Minecraft-skin 3D preview.
* Modeling editor UI (edit mode, vertex/edge/face selection, gizmos, UV editor, loop cut, knife), paint UI
  (brush panel, layers, symmetry), a Simulation dock (pause/step/scrub buttons, watch list) for `sim_debug`.
* `game_ai` (behaviour trees, state machines, utility AI) and `world_kit` (day/night cycle, camera rig, interactable
  and detector nodes) were planned and never written.

**Bigger features Unreal/Unity have** (rough order of value): visual scripting, in-editor terrain sculpt and foliage,
ragdoll/physics-asset tools and retargeting, level streaming, a profiler dock for the `sim_debug` data, dialogue/quest
tooling and localisation workflow, VFX graph, UI-toolkit-style layouts, an add-on package manager.

## 7. Working notes for the sandbox

* `misc/voxel/` has the tools: `gen_check_headers.py` (generates `*.gen.h` into a side folder without SCons),
  `syncheck.sh` (`g++ -fsyntax-only` against real engine headers; run from the engine root, e.g.
  `python3 misc/voxel/gen_check_headers.py . /tmp/voxel_gen` once, then
  `misc/voxel/syncheck.sh modules/asset_bridge/editor/import_hub_window.cpp -Imodules/asset_bridge`),
  `mutate.py` (copy-and-patch mutation runner; a hung or crashing mutant counts as caught), and `mutations/*.json`
  (the bug lists). Run python with `PYTHONDONTWRITEBYTECODE=1` and never zip `__pycache__`.
* Standalone test build line (from the module folder, it is also at the top of every test):
  `g++ -std=c++17 -fsanitize=address,undefined -fno-sanitize-recover=undefined -Wall -Wextra -I. -Itests_standalone tests_standalone/<test>.cpp`
  (add `-DHAVE_ZLIB -lz` for the `.unitypackage` tests).
* A background process is usually killed when a reply ends: run long jobs (mutation checks take minutes) in the
  foreground, in chunks under 10 minutes; the sandbox had 2 cores. Do not claim a run finished unless you saw its output.
* Do not weaken the code or the tests to make a check pass; add a test instead, or explain why a mutant is equivalent.
* Never fabricate verification. If something could only be checked by syntax, say "syntax-checked", not "works".
