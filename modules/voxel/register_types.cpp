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

#include "voxel_library.h"
#include "voxel_world.h"

#include "core/object/class_db.h"

void initialize_voxel_module(ModuleInitializationLevel p_level) {
	if (p_level == MODULE_INITIALIZATION_LEVEL_SCENE) {
		GDREGISTER_CLASS(VoxelLibrary);
		GDREGISTER_CLASS(VoxelWorld);
	}
}

void uninitialize_voxel_module(ModuleInitializationLevel p_level) {
	// Nothing to do here.
}
