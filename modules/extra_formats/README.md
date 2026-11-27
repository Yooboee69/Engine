# Extra Formats (VOXEL ENGINE, made by ANTISPIRAL)

Imports three mesh formats that Godot does not read: **STL**, **PLY** and **MagicaVoxel (.vox)**. Drop
the file into the project; it appears in the FileSystem dock like a glTF or OBJ file and has the same
Import dock (Scene import). Each file becomes a scene: a `Node3D` holding one `MeshInstance3D`.

| Format | What is read | What is not |
|---|---|---|
| STL (ASCII and binary) | Triangles. Several `solid` blocks are merged | Facet normals (recomputed, files often carry wrong ones), the colour bits of binary STL, names |
| PLY (ASCII, binary little/big endian) | Vertices with optional normals and colours (`red/green/blue/alpha` or `r/g/b/a`, 8-bit, 16-bit or float), faces of any size (split as a fan from the first corner) | Texture coordinates, edges, triangle strips, other elements. A file without faces (a point cloud) is refused |
| MagicaVoxel `.vox` | Models, the 256-colour palette, the scene graph (translations, 90-degree rotations, hidden nodes) | Materials (glass, emissive, ...), layers, cameras, animation, per-model names |

## Import options (Import dock)

* **Scale** - multiplies every coordinate. For `.vox` it is the size of one voxel (default 0.1).
* **Z Up** (STL, PLY) - the file's Z axis is "up"; the mesh is rotated so Z becomes the engine's Y.
  Default on for STL (CAD programs use Z up) and off for PLY. `.vox` files are always Z-up.
* **Smooth Shading** (STL, PLY without normals) - average normals across shared vertices. Off = flat
  faces, which is what an STL describes.
* **Ground Origin** (`.vox`) - stand the model on y = 0, centred on x and z.

Vertex colours (PLY, `.vox`) are applied through a `StandardMaterial3D` that uses the vertex colour as
albedo, treated as sRGB.

## Things you should know

* **Voxel meshes** are built by emitting every voxel face that touches an empty cell (hidden faces are
  skipped). There is no greedy merging, so a big solid model makes many triangles. A scene with more
  than 4 000 000 voxels is refused.
* Files larger than 512 MB are refused. Limits also exist for triangle/vertex counts (20 million
  triangles for STL, 20 million vertices / 40 million faces for PLY).
* Winding: files store triangles counter-clockwise; the engine's front faces are clockwise, so the
  importer flips every triangle. This was checked by tests (the right-hand normal of every imported
  triangle points against its stored normal), not by looking at a render.
* Warnings about the file (cut-short files, skipped faces, ...) are printed to the editor log.

## What was verified, and what was not

Verified here (no engine, no GPU):

* All parsing and mesh code is engine-free C++ in header files and is tested on its own with
  AddressSanitizer + UBSan: `tests_standalone/test_mesh_stl_ply.cpp` (text/number parsing, mesh maths,
  STL, PLY), `test_vox.cpp` (VOX parser, scene graph, mesher) and `test_extra_import.cpp` (the whole
  pipeline). Files are built by writers inside the tests, every truncation point of the sample files
  is tried, and random corruption runs thousands of times.
* The tests were checked for blind spots by mutation testing (deliberately breaking the code one way at
  a time and requiring a failing test). 270 deliberate bugs were tried: 168 against the text/byte/mesh
  helpers and the STL and PLY readers, 102 against the VOX parser and mesher. The first run missed 59 of
  them (mostly boundary checks, type aliases, signed reads, byte order of wide numbers, and the scene-graph
  limits); tests were added for each, and in the last full run **259 of 270 were caught**. The other 11 are
  judged to be *equivalent* changes that cannot alter any result (my reading of the code, not a proof):
  an exponent limit that the later "is it finite" check duplicates; "is it negative" checks that the
  unsigned size comparison next to them already covers (MAIN content size, chunk size, XYZI count, string
  length, shape model number); count-versus-remaining-bytes pre-checks for scene-node lists and
  dictionaries (a count that is too large fails a moment later with the same outcome); resetting an
  unusable rotation to identity (the decoder leaves the matrix untouched when it refuses); and the bounds
  test on neighbour cells in the mesher (cells outside the range are never stored).
  The bug lists are in `misc/voxel/mutations/`. This shows that *these* bugs are noticed, nothing more.
* `editor/extra_format_importer.cpp` and `register_types.cpp` were syntax-checked against the engine's
  real headers (editor build and non-editor build). They have **not** been compiled into a binary or run.

**Not verified:**

* No STL/PLY/VOX file written by real software (a CAD program, Blender, MagicaVoxel) was available. The
  test files come from builders that follow the published format descriptions, so a misreading shared
  by the builder and the reader would not be caught.
* MagicaVoxel specifics rest on my reading of its format description and are the most likely place for a
  bug: the rotation byte of scene-graph transforms, that a model is centred on its transform
  (cell index minus half the model size, rounded down), and that palette entry *i* in the file belongs to
  voxel colour *i + 1*. A file with rotated parts produces a warning in the editor log for that reason.
  Files without a palette get a grey ramp, because MagicaVoxel's default palette is not included.
* Nothing was rendered; the mesh, normals and material were never seen on screen.
* The scene-import integration (options appearing in the Import dock, re-import, the
  `EditorSceneFormatImporter` registration) follows how the engine registers its glTF importer but has
  never run.

## Code

| File | What |
|---|---|
| `text_scan.h`, `byte_read.h` | Locale-independent number parsing, tokenizer, endian-safe readers |
| `mesh_data.h` | Mesh container, validation, flat/smooth normals, welding, winding flip, Z-up rotation |
| `stl_parser.h`, `ply_parser.h`, `vox_parser.h` | The three readers |
| `vox_mesher.h` | Voxel scene -> triangles |
| `extra_import.h` | File extension -> reader -> normals -> transform -> engine mesh |
| `editor/extra_format_importer.*` | Turns the result into engine resources (editor builds only) |
| `register_types.*`, `SCsub`, `config.py` | Module plumbing |
| `tests_standalone/` | Standalone tests, build line at the top of each file |
