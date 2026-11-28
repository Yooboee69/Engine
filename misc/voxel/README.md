# Development tooling (not part of the engine)

Used to check the new modules on a machine that has only g++ and Python (no SCons build, no GPU).

| File | What it does |
|---|---|
| `gen_check_headers.py` | Produces the `*.gen.h` headers a real build would generate (version, authors / donors / license, splash and app icon, module list, module registration `.cpp`, doc class paths, GDExtension wrappers ...) into a side folder, by running the engine's own generator functions. Two of them (`certs_compressed.gen.h`, `gdextension_interface_dump.gen.h`) hold uncompressed stand-in data because the sandbox has no zstd: they type-check like the real ones but must never be used for a real build. The only thing it leaves in the source tree is Python's `__pycache__` folders: run it with `PYTHONDONTWRITEBYTECODE=1`, and do not zip them. |
| `syncheck.sh` | `g++ -fsyntax-only` of one source file against the real engine headers (editor configuration by default). Catches wrong names, signatures and missing includes; it does **not** link or run anything. |
| `check_all.sh` | **Start here.** One command (about 3.5 minutes on 2 cores) that repeats every check possible without an engine build: generates headers, syntax-checks all module sources in editor / template_debug / template_release configuration and the generated registration file, syntax-checks the engine files the rebrand and Simple Mode edits touched (a file whose own system headers are missing on this machine is reported SKIP, not FAIL), runs `linkcheck.py`, and runs the standalone tests under ASan + UBSan. Exit status 1 if anything failed. |
| `linkcheck.py` | Partial link check: compiles every editor-build module source to an object file and reports (1) symbols the modules declare and use but never define, (2) strong symbols defined in more than one object, (3) module types at global scope that share a name with an engine type (silent ODR problem). Shown to catch each of the three when planted on purpose. It cannot see missing engine symbols or anything at run time. |
| `smoke/run_smoke.sh` | Headless smoke test of a **built editor binary** (`misc/voxel/smoke/run_smoke.sh <binary>`; CI runs it as the `smoke` job). Imports tiny STL / PLY / VOX files with the real importer, checks classes and singletons, and starts the editor to check that the Animation / Textures / Import Assets buttons exist and open their windows. Written without an engine binary, so the GDScript parts may need fixes on first use. |
| `mutate.py` | Mutation check: applies one deliberate bug at a time to a copy of a module, rebuilds that module's standalone test and reports KILLED (test failed, good) or SURVIVED (a gap in the tests). Hanging or crashing mutants count as killed. |
| `mutations/*.json` | The deliberate bugs used for each module (`old` text, `new` text, optional `file`/`nth`). `make_*_mut.py` generate some of them. |

Everything at once (from the engine root):

    misc/voxel/check_all.sh /tmp/voxel_check

Single steps (the test build line is at the top of each test file):

    python3 misc/voxel/gen_check_headers.py . /tmp/voxel_gen
    misc/voxel/syncheck.sh modules/extra_formats/editor/extra_format_importer.cpp -Imodules/extra_formats

    cd modules/extra_formats
    python3 ../../misc/voxel/mutate.py . stl_parser.h tests_standalone/test_mesh_stl_ply.cpp ../../misc/voxel/mutations/extra_core.json
    python3 ../../misc/voxel/mutate.py . vox_parser.h tests_standalone/test_vox.cpp ../../misc/voxel/mutations/extra_vox.json

`mutate.py` takes extra g++ arguments after the JSON file (for example `-DHAVE_ZLIB -lz` for the
`.unitypackage` tests). Mutation testing proves only that *these* deliberate bugs are noticed.
