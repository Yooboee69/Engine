/**************************************************************************/
/*  extra_format_importer.h                                               */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

#include "editor/import/3d/resource_importer_scene.h"

// Imports .stl, .ply and .vox files as scenes (a Node3D holding one mesh), through the same import
// dock as glTF / OBJ. All parsing lives in the engine-free headers of this module.
class EditorSceneFormatImporterExtraMesh : public EditorSceneFormatImporter {
	GDCLASS(EditorSceneFormatImporterExtraMesh, EditorSceneFormatImporter);

public:
	virtual void get_extensions(List<String> *r_extensions) const override;
	virtual Node *import_scene(const String &p_path, uint32_t p_flags, const HashMap<StringName, Variant> &p_options, List<String> *r_missing_deps, Error *r_err = nullptr) override;
	virtual void get_import_options(const String &p_path, List<ResourceImporter::ImportOption> *r_options) override;
};
