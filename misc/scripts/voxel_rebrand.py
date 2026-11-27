#!/usr/bin/env python3
"""VOXEL ENGINE rebrand pass: renames user-visible "Godot" strings to "VOXEL ENGINE".

Run from the engine root:  python3 misc/scripts/voxel_rebrand.py [--dry-run]

Only text inside C/C++/Obj-C string literals is touched. Anything that must stay Godot is left alone:
  * license / copyright attribution ("Godot Engine contributors"),
  * compatibility wording ("Godot 2", "Godot 3", "Godot 4", AssetLib / GDExtension version checks),
  * the "Godot Physics" backend name, identifiers, icon names, application ids and URLs.
Safe to re-run (idempotent).
"""

import os
import re
import sys

DRY = "--dry-run" in sys.argv
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))

SCAN_DIRS = ["main", "editor", "platform", "scene", "core", "servers", "drivers"]
EXTS = (".cpp", ".h", ".mm", ".inc")

SKIP_DIR_PARTS = (
    "editor/translations",
    "editor/project_upgrade",
    "platform/android/java",
    "core/extension",
    "thirdparty",
)
SKIP_FILES = {
    "editor_color_map.cpp",
    "editor_icons.cpp",
    "editor_theme_manager.cpp",
    "editor_settings.cpp",
    "jni_utils.cpp",
    "asset_library_editor_plugin.cpp",
    "gdextension_library_loader.cpp",
}

LITERAL = re.compile(r'"(?:[^"\\\n]|\\.)*"')
KEEP = re.compile(
    r"Godot ?[234]\b|Godot ?3\.x|Godot Physics|Godot Engine contributors|Godot Contributors|"
    r"godotengine|Godot version|Godot versions|Juan Linietsky|GDExtension|build_deps|org/godot"
)
WORD = re.compile(r"\bGodot(?: Engine)?\b(?!-)")


def fix_literal(lit, line):
    if "Godot" not in lit or KEEP.search(lit):
        return lit
    if lit == '"Godot"' and ("SNAME(" in line or "class_str" in line):
        return lit
    if 'appname = "Godot' in line or 'appname = "Godot."' in line:
        return lit.replace("Godot", "VoxelEngine")
    return WORD.sub("VOXEL ENGINE", lit)


def process(path):
    with open(path, "r", encoding="utf-8", errors="surrogateescape") as f:
        src = f.read()
    out_lines = []
    changed = 0
    for line in src.split("\n"):
        stripped = line.lstrip()
        if stripped.startswith("//") or stripped.startswith("*") or stripped.startswith("/*") or "#include" in line:
            out_lines.append(line)
            continue
        new = LITERAL.sub(lambda m: fix_literal(m.group(0), line), line)
        if new != line:
            changed += 1
        out_lines.append(new)
    if changed and not DRY:
        with open(path, "w", encoding="utf-8", errors="surrogateescape", newline="") as f:
            f.write("\n".join(out_lines))
    return changed


def main():
    total_files = total_lines = 0
    for d in SCAN_DIRS:
        for dirpath, _, files in os.walk(os.path.join(ROOT, d)):
            rel = os.path.relpath(dirpath, ROOT).replace("\\", "/")
            if any(p in rel + "/" for p in SKIP_DIR_PARTS):
                continue
            for fn in files:
                if not fn.endswith(EXTS) or fn.endswith(".gen.h") or fn in SKIP_FILES:
                    continue
                n = process(os.path.join(dirpath, fn))
                if n:
                    total_files += 1
                    total_lines += n
                    print(f"{rel}/{fn}: {n} line(s)")
    print(f"{'would change' if DRY else 'changed'} {total_lines} line(s) in {total_files} file(s)")


if __name__ == "__main__":
    main()
