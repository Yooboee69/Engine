#!/usr/bin/env python3
"""Generate the *.gen.h headers that engine sources include, WITHOUT SCons, into a side directory.

This lets `g++ -fsyntax-only` check engine/module sources against the real engine headers on a box
where SCons or a full build is not available. It runs the engine's own generator functions
(core/object/make_virtuals.py, core/extension/make_wrappers.py, ...) through tiny stand-ins for
SCons nodes, so the output is what a real build would produce. The only thing left in the source tree
is Python's __pycache__ folders (run with PYTHONDONTWRITEBYTECODE=1 and do not zip them).

usage: gen_check_headers.py <engine_root> <out_dir> [module ...]
"""

import os
import sys

root = os.path.abspath(sys.argv[1])
out = os.path.abspath(sys.argv[2])
modules = sys.argv[3:]

sys.path.insert(0, root)
os.chdir(root)


class Node:
    """Minimal stand-in for an SCons node: str(node) is its path, .read() is its value."""

    def __init__(self, path=None, value=None):
        self.path = path
        self.value = value

    def __str__(self):
        return self.path

    def read(self):
        return self.value


def target(rel):
    p = os.path.join(out, rel)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    return [Node(p)]


def load(path, name):
    import importlib.util

    spec = importlib.util.spec_from_file_location(name, os.path.join(root, path))
    mod = importlib.util.module_from_spec(spec)
    sys.path.insert(0, os.path.dirname(os.path.join(root, path)))
    spec.loader.exec_module(mod)
    return mod


made = []

mv = load("core/object/make_virtuals.py", "make_virtuals")
mv.run(target("core/object/gdvirtual.gen.h"), [], None)
made.append("core/object/gdvirtual.gen.h")

mw = load("core/extension/make_wrappers.py", "make_wrappers")
mw.run(target("core/extension/ext_wrappers.gen.h"), [], None)
made.append("core/extension/ext_wrappers.gen.h")

mi = load("core/extension/make_interface_header.py", "make_interface_header")
mi.run(target("core/extension/gdextension_interface.gen.h"), [Node(os.path.join(root, "core/extension/gdextension_interface.json"))], None)
made.append("core/extension/gdextension_interface.gen.h")

# Version header: values mirror version.py (what methods.get_version_info reads).
import version as ver  # noqa: E402

info = dict(
    short_name=ver.short_name,
    name=ver.name,
    major=ver.major,
    minor=ver.minor,
    patch=ver.patch,
    status=ver.status,
    build="check",
    module_config=getattr(ver, "module_config", ""),
    website=ver.website,
    docs_branch=getattr(ver, "docs", "latest"),
)
cb = load("core/core_builders.py", "core_builders")
cb.version_info_builder(target("core/version_generated.gen.h"), [Node(value=info)], None)
made.append("core/version_generated.gen.h")
cb.disabled_class_builder(target("core/disabled_classes.gen.h"), [Node(value=[])], None)
made.append("core/disabled_classes.gen.h")

# modules_enabled.gen.h : every module directory that has a config.py (what SCons would enable).
mb = load("modules/modules_builders.py", "modules_builders")
all_mods = sorted(d for d in os.listdir(os.path.join(root, "modules")) if os.path.exists(os.path.join(root, "modules", d, "config.py")))
mb.modules_enabled_builder(target("modules/modules_enabled.gen.h"), [Node(value=all_mods)], None)
made.append("modules/modules_enabled.gen.h")

# Text-only headers (authors / donors / license), generated exactly as core/SCsub does.
cb.make_authors_header(target("core/authors.gen.h"), [Node(os.path.join(root, "AUTHORS.md"))], None)
made.append("core/authors.gen.h")
cb.make_donors_header(target("core/donors.gen.h"), [Node(os.path.join(root, "DONORS.md"))], None)
made.append("core/donors.gen.h")
cb.make_license_header(
    target("core/license.gen.h"), [Node(os.path.join(root, "COPYRIGHT.txt")), Node(os.path.join(root, "LICENSE.txt"))], None
)
made.append("core/license.gen.h")

# Headers whose real build embeds zstd-compressed data. There is no zstd module in the check sandbox, so the
# compression step is replaced by an identity function: the header has the same declarations (so sources that
# include it type-check) but the embedded bytes are NOT valid zstd. Never use these headers for a real build.
import methods  # noqa: E402

methods.compress_buffer_zstd = lambda buf, env: buf
cb.make_certs_header(
    target("core/io/certs_compressed.gen.h"),
    [Node(os.path.join(root, "thirdparty/certs/ca-bundle.crt")), Node(value=False), Node(value="")],
    None,
)
made.append("core/io/certs_compressed.gen.h (builtin certs off)")
md = load("core/extension/make_interface_dumper.py", "make_interface_dumper")
md.run(target("core/extension/gdextension_interface_dump.gen.h"), [Node(os.path.join(root, "core/extension/gdextension_interface.json"))], None)
made.append("core/extension/gdextension_interface_dump.gen.h (data not zstd)")
pb = load("core/profiling/profiling_builders.py", "profiling_builders")
pb.profiler_gen_builder(
    target("core/profiling/profiling.gen.h"),
    [],
    dict(profiler="", profiler_sample_callstack=False, profiler_track_memory=False, profiler_record_on_demand=False),
)
made.append("core/profiling/profiling.gen.h")

# main/*.gen.h (splash, editor splash, app icon): the image files go through the engine's own builder.
mm = load("main/main_builders.py", "main_builders")
mm.make_splash(target("main/splash.gen.h"), [Node(os.path.join(root, "main/splash.png"))], None)
made.append("main/splash.gen.h")
mm.make_splash_editor(target("main/splash_editor.gen.h"), [Node(os.path.join(root, "main/splash_editor.png"))], None)
made.append("main/splash_editor.gen.h")
mm.make_app_icon(target("main/app_icon.gen.h"), [Node(os.path.join(root, "main/app_icon.png"))], None)
made.append("main/app_icon.gen.h")

# editor/doc/doc_data_class_path.gen.h: the class -> doc folder map SConstruct builds from every module's config.py.
doc_paths = {}
for mod_name in all_mods:
    cfg = load(os.path.join("modules", mod_name, "config.py"), "cfg_" + mod_name)
    try:
        for c in cfg.get_doc_classes():
            doc_paths[c] = "modules/" + mod_name + "/" + cfg.get_doc_path()
    except Exception:
        pass
eb = load("editor/editor_builders.py", "editor_builders")
eb.doc_data_class_path_builder(target("editor/doc/doc_data_class_path.gen.h"), [Node(value=doc_paths)], None)
made.append("editor/doc/doc_data_class_path.gen.h")

# modules/register_module_types.gen.cpp for the VOXEL ENGINE modules (or the modules named on the command line):
# this is the file that calls initialize_<name>_module / uninitialize_<name>_module, so it proves the names declared
# in each register_types.h match what the build system will call.
own_mods = modules or ["voxel", "game_framework", "modeling", "cutscene", "sim_debug", "animation_studio", "texture_studio", "asset_bridge", "extra_formats"]
from collections import OrderedDict  # noqa: E402

mb.register_module_types_builder(
    target("modules/register_module_types.gen.cpp"), [Node(value=OrderedDict((m, "modules/" + m) for m in own_mods))], None
)
made.append("modules/register_module_types.gen.cpp (" + ", ".join(own_mods) + ")")

for m in made:
    print("generated", m)
