/**************************************************************************/
/*  voxel_library.h                                                       */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

#include "voxel_core.h"

#include "core/io/resource.h"
#include "core/math/vector2i.h"
#include "scene/resources/texture.h"

class VoxelLibrary : public Resource {
	GDCLASS(VoxelLibrary, Resource);

public:
	static constexpr int MAX_BLOCKS = 256;

	struct Block {
		bool defined = false;
		String name;
		Color color = Color(1, 1, 1, 1);
		bool solid = true;
		bool transparent = false;
		Vector2i tile_top = Vector2i(-1, -1);
		Vector2i tile_bottom = Vector2i(-1, -1);
		Vector2i tile_side = Vector2i(-1, -1);
	};

private:
	Vector<Block> blocks;
	Ref<Texture2D> atlas;
	int atlas_columns = 1;
	int atlas_rows = 1;

	Array _get_blocks() const;
	void _set_blocks(const Array &p_blocks);

protected:
	static void _bind_methods();

public:
	VoxelLibrary();

	void define_block(int p_id, const String &p_name, const Color &p_color, bool p_solid = true, bool p_transparent = false);
	void set_block_tiles(int p_id, const Vector2i &p_top, const Vector2i &p_bottom, const Vector2i &p_side);
	int get_block_count() const { return blocks.size(); }
	bool has_block(int p_id) const { return p_id >= 0 && p_id < blocks.size() && blocks[p_id].defined; }
	String get_block_name(int p_id) const;
	Color get_block_color(int p_id) const;
	bool is_block_solid(int p_id) const;
	bool is_block_transparent(int p_id) const;
	int find_block(const String &p_name) const;

	void set_atlas(const Ref<Texture2D> &p_atlas);
	Ref<Texture2D> get_atlas() const { return atlas; }
	void set_atlas_columns(int p_columns);
	int get_atlas_columns() const { return atlas_columns; }
	void set_atlas_rows(int p_rows);
	int get_atlas_rows() const { return atlas_rows; }

	void fill_table(VoxelCore::BlockTable &r_table) const;

	static Ref<VoxelLibrary> create_default();
};
