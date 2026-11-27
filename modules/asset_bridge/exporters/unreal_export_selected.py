"""
VOXEL ENGINE helper for the Unreal Editor: export the assets selected in the Content Browser to files
that the VOXEL ENGINE can import (FBX for meshes, PNG for textures, WAV for sounds).

STATUS: UNTESTED. This script was written from memory of Unreal's Python API without access to an
Unreal Editor. It has never been run. Read it, run it on a throwaway project first, and expect to adjust
the class -> format table below: which formats an exporter accepts depends on the Unreal version and
on which plugins are enabled.

How to use (Unreal Editor 5, "Python Editor Script Plugin" enabled):
  1. Select assets in the Content Browser.
  2. Tools > Execute Python Script... and pick this file (or paste it into the Output Log's Python console).
  3. Set OUTPUT_DIR below first. Files appear there, one per asset, named after the asset.
Materials, Blueprints, levels and Niagara systems cannot be exported to a portable format by this
script; it lists them so you know what was left out.
"""

import os

import unreal

OUTPUT_DIR = os.path.join(os.path.expanduser("~"), "voxel_engine_export")

# asset class name -> file extension the exporter is asked for
FORMATS = {
    "StaticMesh": ".fbx",
    "SkeletalMesh": ".fbx",
    "AnimSequence": ".fbx",
    "Texture2D": ".png",
    "SoundWave": ".wav",
}


def export_selected():
    os.makedirs(OUTPUT_DIR, exist_ok=True)
    assets = unreal.EditorUtilityLibrary.get_selected_assets()
    if not assets:
        unreal.log_warning("Nothing is selected in the Content Browser.")
        return

    exported, skipped, failed = [], [], []
    for asset in assets:
        class_name = asset.get_class().get_name()
        ext = FORMATS.get(class_name)
        if ext is None:
            skipped.append("%s (%s)" % (asset.get_name(), class_name))
            continue
        path = os.path.join(OUTPUT_DIR, asset.get_name() + ext)

        task = unreal.AssetExportTask()
        task.object = asset
        task.filename = path
        task.automated = True  # no option dialogs
        task.prompt = False
        task.replace_identical = True
        task.exporter = None  # let the engine choose the exporter from the class and extension

        try:
            ok = unreal.Exporter.run_asset_export_task(task)
        except Exception as error:  # the exact exceptions vary by Unreal version
            unreal.log_warning("Export of %s raised: %s" % (asset.get_name(), error))
            ok = False
        (exported if ok else failed).append(path if ok else asset.get_name())

    unreal.log("Exported %d file(s) to %s" % (len(exported), OUTPUT_DIR))
    for name in skipped:
        unreal.log_warning("Not exported (no portable format known): " + name)
    for name in failed:
        unreal.log_warning("Export failed: " + name)


export_selected()
