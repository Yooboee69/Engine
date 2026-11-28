#!/usr/bin/env python3
"""Writes three tiny test files (STL, PLY, MagicaVoxel .vox) into the folder given as argument.

usage: make_test_assets.py <out_dir>

The files are written from the public format descriptions, not with the importer's own code, so they
exercise the importers the way real files would (still: tiny, hand-made, not from real software).
"""
import os
import struct
import sys

out = sys.argv[1]
os.makedirs(out, exist_ok=True)

# --- box.stl: ASCII STL, a 2 x 3 x 4 box with a corner at the origin (Z is the long axis) --------------------
X, Y, Z = 2.0, 3.0, 4.0
v = [(0, 0, 0), (X, 0, 0), (X, Y, 0), (0, Y, 0), (0, 0, Z), (X, 0, Z), (X, Y, Z), (0, Y, Z)]
quads = [  # counter-clockwise seen from outside
    (0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (2, 3, 7, 6), (1, 2, 6, 5), (3, 0, 4, 7),
]
normals = [(0, 0, -1), (0, 0, 1), (0, -1, 0), (0, 1, 0), (1, 0, 0), (-1, 0, 0)]
lines = ["solid box"]
for q, n in zip(quads, normals):
    for tri in ((q[0], q[1], q[2]), (q[0], q[2], q[3])):
        lines.append("  facet normal %g %g %g" % n)
        lines.append("    outer loop")
        for i in tri:
            lines.append("      vertex %g %g %g" % v[i])
        lines.append("    endloop")
        lines.append("  endfacet")
lines.append("endsolid box")
open(os.path.join(out, "box.stl"), "w").write("\n".join(lines) + "\n")

# --- quad.ply: ASCII PLY, one coloured quad made of two triangles (Y is up) ---------------------------------
ply = """ply
format ascii 1.0
comment smoke test
element vertex 4
property float x
property float y
property float z
property uchar red
property uchar green
property uchar blue
element face 2
property list uchar int vertex_indices
end_header
0 0 0 255 0 0
2 0 0 0 255 0
2 1 0 0 0 255
0 1 0 255 255 0
3 0 1 2
3 0 2 3
"""
open(os.path.join(out, "quad.ply"), "w").write(ply)


# --- block.vox: MagicaVoxel version 150, one 4 x 3 x 2 model, every voxel colour index 1 (red) -------------
def chunk(cid, content=b"", children=b""):
    return cid + struct.pack("<II", len(content), len(children)) + content + children


size = chunk(b"SIZE", struct.pack("<III", 4, 3, 2))
vox = [(x, y, z, 1) for z in range(2) for y in range(3) for x in range(4)]
xyzi = chunk(b"XYZI", struct.pack("<I", len(vox)) + bytes(c for t in vox for c in t))
pal = bytearray()
for i in range(256):
    pal += bytes((255, 0, 0, 255)) if i == 0 else bytes((i, i, i, 255))  # file entry 0 is colour index 1
rgba = chunk(b"RGBA", bytes(pal))
main = chunk(b"MAIN", b"", size + xyzi + rgba)
open(os.path.join(out, "block.vox"), "wb").write(b"VOX " + struct.pack("<I", 150) + main)
print("wrote box.stl quad.ply block.vox to", out)
