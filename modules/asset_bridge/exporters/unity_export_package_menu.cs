// VOXEL ENGINE helper for the Unity Editor: adds  Assets > VOXEL ENGINE > Export Selection as .unitypackage.
//
// STATUS: UNTESTED. Written from memory of Unity's editor API without a Unity install; it has never been
// compiled or run. Unity's own  Assets > Export Package...  produces the same kind of file and is the
// better-known route; this only saves the dialog.
//
// Put this file in a folder called "Editor" inside your Unity project's Assets folder, select the assets
// (folders are included recursively, with the things they depend on), then use the menu item. The
// resulting .unitypackage can be opened in the VOXEL ENGINE's "Import Assets" window.

#if UNITY_EDITOR
using System.Collections.Generic;
using UnityEditor;
using UnityEngine;

public static class VoxelEngineExport
{
    [MenuItem("Assets/VOXEL ENGINE/Export Selection as .unitypackage")]
    public static void ExportSelection()
    {
        var paths = new List<string>();
        foreach (var guid in Selection.assetGUIDs)
        {
            paths.Add(AssetDatabase.GUIDToAssetPath(guid));
        }
        if (paths.Count == 0)
        {
            Debug.LogWarning("Select at least one asset or folder in the Project window first.");
            return;
        }
        string file = EditorUtility.SaveFilePanel("Export for VOXEL ENGINE", "", "export.unitypackage", "unitypackage");
        if (string.IsNullOrEmpty(file))
        {
            return;
        }
        AssetDatabase.ExportPackage(paths.ToArray(), file, ExportPackageOptions.Recurse | ExportPackageOptions.IncludeDependencies);
        Debug.Log("Exported " + paths.Count + " selection(s) to " + file);
    }
}
#endif
