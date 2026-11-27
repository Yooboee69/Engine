"""
VOXEL ENGINE helper for Blender: export the open .blend file as a binary glTF (.glb) that the engine
imports natively. Useful when Blender is not set up in the engine's editor settings.

STATUS: UNTESTED. Written from memory of Blender's Python API without a Blender install; it has never
been run. It uses only the stock glTF exporter operator (bpy.ops.export_scene.gltf).

From a terminal (the part after "--" is the output path; it defaults to the .blend's name with .glb):
    blender -b scene.blend --python blender_export_for_voxel_engine.py -- scene.glb
Or open this file in Blender's Scripting tab and press Run to export next to the .blend file.
"""

import os
import sys

import bpy


def main():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    if args:
        out = args[0]
    elif bpy.data.filepath:
        out = os.path.splitext(bpy.data.filepath)[0] + ".glb"
    else:
        raise SystemExit("Save the .blend file first, or pass an output path after '--'.")
    # export_apply: bake modifiers into the exported meshes.
    bpy.ops.export_scene.gltf(filepath=out, export_format="GLB", export_apply=True)
    print("Exported", out)


main()
