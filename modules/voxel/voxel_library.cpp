/**************************************************************************/
/*  voxel_library.cpp                                                     */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#include "voxel_library.h"

#include "core/object/class_db.h"

VoxelLibrary::VoxelLibrary() {
	// Block 0 is always air.
	Block air;
	air.defined = true;
	air.name = "air";
	air.solid = false;
	air.transparent = true;
	blocks.push_back(air);
}

void VoxelLibrary::define_block(int p_id, const String &p_name, const Color &p_color, bool p_solid, bool p_transparent) {
	ERR_FAIL_COND_MSG(p_id <= 0 || p_id >= MAX_BLOCKS, vformat("Block id must be in the range 1-%d (0 is reserved for air).", MAX_BLOCKS - 1));
	if (p_id >= blocks.size()) {
		blocks.resize(p_id + 1);
	}
	Block &b = blocks.write[p_id];
	b.defined = true;
	b.name = p_name;
	b.color = p_color;
	b.solid = p_solid;
	b.transparent = p_transparent;
	emit_changed();
}

void VoxelLibrary::set_block_tiles(int p_id, const Vector2i &p_top, const Vector2i &p_bottom, const Vector2i &p_side) {
	ERR_FAIL_COND_MSG(!has_block(p_id) || p_id == 0, "Unknown block id.");
	Block &b = blocks.write[p_id];
	b.tile_top = p_top;
	b.tile_bottom = p_bottom;
	b.tile_side = p_side;
	emit_changed();
}

String VoxelLibrary::get_block_name(int p_id) const {
	ERR_FAIL_COND_V(!has_block(p_id), String());
	return blocks[p_id].name;
}

Color VoxelLibrary::get_block_color(int p_id) const {
	ERR_FAIL_COND_V(!has_block(p_id), Color());
	return blocks[p_id].color;
}

bool VoxelLibrary::is_block_solid(int p_id) const {
	ERR_FAIL_COND_V(!has_block(p_id), false);
	return blocks[p_id].solid;
}

bool VoxelLibrary::is_block_transparent(int p_id) const {
	ERR_FAIL_COND_V(!has_block(p_id), false);
	return blocks[p_id].transparent;
}

int VoxelLibrary::find_block(const String &p_name) const {
	for (int i = 0; i < blocks.size(); i++) {
		if (blocks[i].defined && blocks[i].name == p_name) {
			return i;
		}
	}
	return -1;
}

void VoxelLibrary::set_atlas(const Ref<Texture2D> &p_atlas) {
	atlas = p_atlas;
	emit_changed();
}

void VoxelLibrary::set_atlas_columns(int p_columns) {
	atlas_columns = MAX(1, p_columns);
	emit_changed();
}

void VoxelLibrary::set_atlas_rows(int p_rows) {
	atlas_rows = MAX(1, p_rows);
	emit_changed();
}

void VoxelLibrary::fill_table(VoxelCore::BlockTable &r_table) const {
	r_table = VoxelCore::BlockTable();
	r_table.use_atlas = atlas.is_valid();
	r_table.atlas_cols = atlas_columns;
	r_table.atlas_rows = atlas_rows;
	for (int i = 0; i < blocks.size() && i < MAX_BLOCKS; i++) {
		const Block &b = blocks[i];
		if (!b.defined) {
			continue;
		}
		r_table.solid[i] = b.solid;
		r_table.transparent[i] = b.transparent;
		r_table.color[i][0] = b.color.r;
		r_table.color[i][1] = b.color.g;
		r_table.color[i][2] = b.color.b;
		r_table.color[i][3] = b.color.a;
		const Vector2i tiles[3] = { b.tile_top, b.tile_bottom, b.tile_side };
		for (int k = 0; k < 3; k++) {
			if (tiles[k].x >= 0 && tiles[k].y >= 0 && tiles[k].x < atlas_columns && tiles[k].y < atlas_rows) {
				r_table.tile[i][k] = tiles[k].y * atlas_columns + tiles[k].x;
			}
		}
	}
}

Array VoxelLibrary::_get_blocks() const {
	Array out;
	for (int i = 1; i < blocks.size(); i++) {
		const Block &b = blocks[i];
		Dictionary d;
		d["id"] = i;
		d["defined"] = b.defined;
		d["name"] = b.name;
		d["color"] = b.color;
		d["solid"] = b.solid;
		d["transparent"] = b.transparent;
		d["tile_top"] = b.tile_top;
		d["tile_bottom"] = b.tile_bottom;
		d["tile_side"] = b.tile_side;
		out.push_back(d);
	}
	return out;
}

void VoxelLibrary::_set_blocks(const Array &p_blocks) {
	blocks.resize(1); // Keep air.
	for (int i = 0; i < p_blocks.size(); i++) {
		const Dictionary d = p_blocks[i];
		if (!d.has("id") || !bool(d.get("defined", true))) {
			continue;
		}
		const int id = d["id"];
		if (id <= 0 || id >= MAX_BLOCKS) {
			continue;
		}
		if (id >= blocks.size()) {
			blocks.resize(id + 1);
		}
		Block &b = blocks.write[id];
		b.defined = true;
		b.name = d.get("name", String());
		b.color = d.get("color", Color(1, 1, 1, 1));
		b.solid = d.get("solid", true);
		b.transparent = d.get("transparent", false);
		b.tile_top = d.get("tile_top", Vector2i(-1, -1));
		b.tile_bottom = d.get("tile_bottom", Vector2i(-1, -1));
		b.tile_side = d.get("tile_side", Vector2i(-1, -1));
	}
	emit_changed();
}

Ref<VoxelLibrary> VoxelLibrary::create_default() {
	Ref<VoxelLibrary> lib;
	lib.instantiate();
	lib->define_block(1, "grass", Color(0.36, 0.62, 0.25));
	lib->define_block(2, "dirt", Color(0.45, 0.31, 0.19));
	lib->define_block(3, "stone", Color(0.50, 0.50, 0.52));
	lib->define_block(4, "sand", Color(0.86, 0.80, 0.52));
	lib->define_block(5, "water", Color(0.20, 0.42, 0.80, 0.6), false, true);
	lib->define_block(6, "wood", Color(0.40, 0.27, 0.14));
	lib->define_block(7, "leaves", Color(0.20, 0.50, 0.16));
	lib->define_block(8, "snow", Color(0.95, 0.97, 1.0));
	lib->define_block(9, "bedrock", Color(0.16, 0.16, 0.18));
	lib->define_block(10, "cobble", Color(0.42, 0.42, 0.44));
	lib->define_block(11, "brick", Color(0.62, 0.29, 0.24));
	lib->define_block(12, "glass", Color(0.75, 0.90, 0.95, 0.35), true, true);
	return lib;
}

void VoxelLibrary::_bind_methods() {
	ClassDB::bind_method(D_METHOD("define_block", "id", "name", "color", "solid", "transparent"), &VoxelLibrary::define_block, DEFVAL(true), DEFVAL(false));
	ClassDB::bind_method(D_METHOD("set_block_tiles", "id", "top", "bottom", "side"), &VoxelLibrary::set_block_tiles);
	ClassDB::bind_method(D_METHOD("get_block_count"), &VoxelLibrary::get_block_count);
	ClassDB::bind_method(D_METHOD("has_block", "id"), &VoxelLibrary::has_block);
	ClassDB::bind_method(D_METHOD("get_block_name", "id"), &VoxelLibrary::get_block_name);
	ClassDB::bind_method(D_METHOD("get_block_color", "id"), &VoxelLibrary::get_block_color);
	ClassDB::bind_method(D_METHOD("is_block_solid", "id"), &VoxelLibrary::is_block_solid);
	ClassDB::bind_method(D_METHOD("is_block_transparent", "id"), &VoxelLibrary::is_block_transparent);
	ClassDB::bind_method(D_METHOD("find_block", "name"), &VoxelLibrary::find_block);

	ClassDB::bind_method(D_METHOD("set_atlas", "atlas"), &VoxelLibrary::set_atlas);
	ClassDB::bind_method(D_METHOD("get_atlas"), &VoxelLibrary::get_atlas);
	ClassDB::bind_method(D_METHOD("set_atlas_columns", "columns"), &VoxelLibrary::set_atlas_columns);
	ClassDB::bind_method(D_METHOD("get_atlas_columns"), &VoxelLibrary::get_atlas_columns);
	ClassDB::bind_method(D_METHOD("set_atlas_rows", "rows"), &VoxelLibrary::set_atlas_rows);
	ClassDB::bind_method(D_METHOD("get_atlas_rows"), &VoxelLibrary::get_atlas_rows);

	ClassDB::bind_method(D_METHOD("_set_blocks", "blocks"), &VoxelLibrary::_set_blocks);
	ClassDB::bind_method(D_METHOD("_get_blocks"), &VoxelLibrary::_get_blocks);

	ClassDB::bind_static_method("VoxelLibrary", D_METHOD("create_default"), &VoxelLibrary::create_default);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "atlas", PROPERTY_HINT_RESOURCE_TYPE, "Texture2D"), "set_atlas", "get_atlas");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "atlas_columns", PROPERTY_HINT_RANGE, "1,64,1"), "set_atlas_columns", "get_atlas_columns");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "atlas_rows", PROPERTY_HINT_RANGE, "1,64,1"), "set_atlas_rows", "get_atlas_rows");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "blocks", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "_set_blocks", "_get_blocks");
}
