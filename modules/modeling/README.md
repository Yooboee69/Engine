# modeling

Blender-style modeling, texture painting on 3D models, and HTML export - all scriptable.

* `EditableMesh` - polygon mesh with subdivide (Catmull-Clark), extrude, inset, bend, twist, taper,
  mirror, inflate, smooth, merge-by-distance and more. `to_array_mesh()` produces a renderable mesh
  with UVs.
* `MeshPainter` - paint on a model with a soft brush through a ray (mouse picking); undo/redo, save PNG.
* `ModelHtmlExporter` - one self-contained `.html` file with an interactive WebGL viewer (works
  offline and on phones).

```gdscript
# Curve a straight cube
var m = EditableMesh.create_cube(Vector3(2, 2, 2))
m.subdivide(2)                       # rounded cube; 3 levels is nearly a sphere
$MeshInstance3D.mesh = m.to_array_mesh(180.0)

# Bend a plank
var plank = EditableMesh.create_plane(Vector2(4, 1), Vector2i(16, 1))
plank.bend(0, 1, 90.0)

# Recessed panel on top of a box
var box = EditableMesh.create_cube()
var top = box.select_faces_by_normal(Vector3.UP)
box.inset_faces(top, 0.2)
box.extrude_faces(top, -0.3)

# Paint it
var painter = MeshPainter.new()
painter.setup($MeshInstance3D.mesh, Vector2i(1024, 1024), Color.WHITE)
var mat = StandardMaterial3D.new()
mat.albedo_texture = painter.get_texture()
$MeshInstance3D.material_override = mat
painter.paint_ray(local_origin, local_direction, Color.RED, 10.0)   # rays are in mesh-local space

# Export to the web
var ex = ModelHtmlExporter.new()
ex.title = "My model"
ex.export_to_file($MeshInstance3D.mesh, "user://my_model.html", painter.get_image())
```

There is no interactive modeling or painting editor UI yet; these are scripting APIs
(a modeling/paint editor is the natural next step).

Verified: `mesh_core.h`, `paint_core.h` and `html_export.h` have standalone tests in
`tests_standalone/` (run under AddressSanitizer/UBSan); the HTML viewer was rendered in headless
Chromium with WebGL. The engine-facing classes compile against the engine headers; a full engine
build and run has not been done.
