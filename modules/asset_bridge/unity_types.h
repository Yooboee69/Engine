/**************************************************************************/
/*  unity_types.h                                                         */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

// Small engine-independent value types and the Unity -> Godot coordinate conversion.
//
// Unity is left-handed (Y up, +Z forward); Godot is right-handed (Y up, -Z forward). Converting a
// scene means mirroring one axis. The default mirrors X, which keeps "up" and keeps the handedness
// change out of the Y axis; mirroring Z is offered because some pipelines prefer it. A mirror turns
// a rotation about axis (x, y, z) into a rotation about (x, -y, -z) for an X mirror, and about
// (-x, -y, z) for a Z mirror (axial vectors flip with the determinant of the mirror).
//
// NOTE: which choice makes imported *meshes* line up with converted *scenes* depends on how the
// engine's own model importer orients the model files. That has not been verified here, which is
// why the choice is an option and not hard-wired.

#include "unity_yaml.h"

#include <cmath>
#include <cstdint>
#include <string>

namespace AssetBridge {

struct Vec3 {
	double x = 0.0;
	double y = 0.0;
	double z = 0.0;
};

struct Quat {
	double x = 0.0;
	double y = 0.0;
	double z = 0.0;
	double w = 1.0;
};

struct Color4 {
	double r = 1.0;
	double g = 1.0;
	double b = 1.0;
	double a = 1.0;
};

enum class AxisMode {
	FLIP_X, // default
	FLIP_Z,
	NONE, // keep numbers as they are (for assets already authored right-handed)
};

// Reference to an object of another asset: Unity's {fileID: N, guid: G, type: T}.
struct UnityRef {
	int64_t file_id = 0;
	std::string guid;
	int type = 0;

	bool is_null() const { return file_id == 0 && guid.empty(); }
	// A reference inside the same file has no guid.
	bool is_local() const { return file_id != 0 && guid.empty(); }

	static UnityRef from_node(const UnityYaml::Node &p_node) {
		UnityRef r;
		if (p_node.is_map()) {
			r.file_id = p_node.at("fileID").integer();
			r.guid = p_node.at("guid").str();
			r.type = (int)p_node.at("type").integer();
		}
		return r;
	}
};

inline Vec3 read_vec3(const UnityYaml::Node &p_node, const Vec3 &p_default = Vec3()) {
	if (!p_node.is_map()) {
		return p_default;
	}
	Vec3 v;
	v.x = p_node.at("x").num(p_default.x);
	v.y = p_node.at("y").num(p_default.y);
	v.z = p_node.at("z").num(p_default.z);
	return v;
}

inline Quat read_quat(const UnityYaml::Node &p_node) {
	Quat q;
	if (!p_node.is_map()) {
		return q;
	}
	q.x = p_node.at("x").num(0.0);
	q.y = p_node.at("y").num(0.0);
	q.z = p_node.at("z").num(0.0);
	q.w = p_node.at("w").num(1.0);
	return q;
}

inline Color4 read_color(const UnityYaml::Node &p_node, const Color4 &p_default = Color4()) {
	if (!p_node.is_map()) {
		return p_default;
	}
	Color4 c;
	c.r = p_node.at("r").num(p_default.r);
	c.g = p_node.at("g").num(p_default.g);
	c.b = p_node.at("b").num(p_default.b);
	c.a = p_node.at("a").num(p_default.a);
	return c;
}

inline Quat normalized(const Quat &p_q) {
	const double len = std::sqrt(p_q.x * p_q.x + p_q.y * p_q.y + p_q.z * p_q.z + p_q.w * p_q.w);
	if (len < 1e-12) {
		return Quat();
	}
	Quat q;
	q.x = p_q.x / len;
	q.y = p_q.y / len;
	q.z = p_q.z / len;
	q.w = p_q.w / len;
	return q;
}

inline Vec3 convert_position(const Vec3 &p_v, AxisMode p_mode) {
	Vec3 v = p_v;
	if (p_mode == AxisMode::FLIP_X) {
		v.x = -v.x;
	} else if (p_mode == AxisMode::FLIP_Z) {
		v.z = -v.z;
	}
	return v;
}

// Rotations are quaternions (x, y, z, w). Scale and sizes are not changed by a mirror.
inline Quat convert_rotation(const Quat &p_q, AxisMode p_mode) {
	Quat q = p_q;
	if (p_mode == AxisMode::FLIP_X) {
		q.y = -q.y;
		q.z = -q.z;
	} else if (p_mode == AxisMode::FLIP_Z) {
		q.x = -q.x;
		q.y = -q.y;
	}
	return q;
}

// Hamilton product a * b (apply b first, then a).
inline Quat quat_mul(const Quat &a, const Quat &b) {
	Quat r;
	r.w = a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z;
	r.x = a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y;
	r.y = a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x;
	r.z = a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w;
	return r;
}

// Rotates a vector by a (normalized) quaternion: q * v * q^-1.
inline Vec3 rotate_vector(const Quat &p_q, const Vec3 &p_v) {
	const Quat q = normalized(p_q);
	const Quat v = { p_v.x, p_v.y, p_v.z, 0.0 };
	const Quat inv = { -q.x, -q.y, -q.z, q.w };
	const Quat r = quat_mul(quat_mul(q, v), inv);
	return Vec3{ r.x, r.y, r.z };
}

// Unity lights and cameras look down local +Z; Godot's look down local -Z. With the Z mirror the
// forward axis flips by itself; with an X mirror (or no mirror) a node's forward stays +Z, so a half
// turn about local Y is added to make it point where it did in Unity.
inline Quat convert_forward_rotation(const Quat &p_q, AxisMode p_mode) {
	const Quat q = convert_rotation(p_q, p_mode);
	if (p_mode == AxisMode::FLIP_Z) {
		return q;
	}
	return quat_mul(q, Quat{ 0.0, 1.0, 0.0, 0.0 });
}

// Row-major 3x3 rotation matrix of a (normalized) quaternion, as Godot's Basis rows.
struct Mat3 {
	double m[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
};

inline Mat3 quat_to_matrix(const Quat &p_q) {
	const Quat q = normalized(p_q);
	const double xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
	const double xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
	const double wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
	Mat3 r;
	r.m[0][0] = 1.0 - 2.0 * (yy + zz);
	r.m[0][1] = 2.0 * (xy - wz);
	r.m[0][2] = 2.0 * (xz + wy);
	r.m[1][0] = 2.0 * (xy + wz);
	r.m[1][1] = 1.0 - 2.0 * (xx + zz);
	r.m[1][2] = 2.0 * (yz - wx);
	r.m[2][0] = 2.0 * (xz - wy);
	r.m[2][1] = 2.0 * (yz + wx);
	r.m[2][2] = 1.0 - 2.0 * (xx + yy);
	return r;
}

// Basis = rotation * scale (each column j of the rotation is multiplied by scale[j]).
inline Mat3 basis_from_trs(const Quat &p_rotation, const Vec3 &p_scale) {
	Mat3 r = quat_to_matrix(p_rotation);
	const double s[3] = { p_scale.x, p_scale.y, p_scale.z };
	for (int i = 0; i < 3; i++) {
		for (int j = 0; j < 3; j++) {
			r.m[i][j] *= s[j];
		}
	}
	return r;
}

} // namespace AssetBridge
