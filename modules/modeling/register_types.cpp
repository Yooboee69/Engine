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

#include "editable_mesh.h"
#include "mesh_painter.h"
#include "model_html_exporter.h"

#include "core/object/class_db.h"

void initialize_modeling_module(ModuleInitializationLevel p_level) {
	if (p_level == MODULE_INITIALIZATION_LEVEL_SCENE) {
		GDREGISTER_CLASS(EditableMesh);
		GDREGISTER_CLASS(MeshPainter);
		GDREGISTER_CLASS(ModelHtmlExporter);
	}
}

void uninitialize_modeling_module(ModuleInitializationLevel p_level) {
	// Nothing to do here.
}
