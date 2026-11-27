/**************************************************************************/
/*  register_types.cpp                                                    */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "register_types.h"

#include "core/object/class_db.h"

#ifdef TOOLS_ENABLED
#include "editor/editor_node.h"
#include "editor/extra_format_importer.h"
#include "editor/import/3d/resource_importer_scene.h"

static void _editor_init() {
	Ref<EditorSceneFormatImporterExtraMesh> importer;
	importer.instantiate();
	ResourceImporterScene::add_scene_importer(importer);
}
#endif

void initialize_extra_formats_module(ModuleInitializationLevel p_level) {
#ifdef TOOLS_ENABLED
	if (p_level == MODULE_INITIALIZATION_LEVEL_EDITOR) {
		GDREGISTER_CLASS(EditorSceneFormatImporterExtraMesh);
		EditorNode::add_init_callback(_editor_init);
	}
#endif
}

void uninitialize_extra_formats_module(ModuleInitializationLevel p_level) {
	// Nothing to do here.
}
