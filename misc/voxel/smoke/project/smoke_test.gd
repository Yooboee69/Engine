extends SceneTree
# Run with:  <voxel binary> --headless --path <project> --script res://smoke_test.gd
# (after an import pass). Checks the VOXEL ENGINE classes are registered and that the STL / PLY / VOX files
# imported by the real editor importer match what the engine-free pipeline produces (res://expected.json).
# Output lines start with "SMOKE:"; the exit code is 0 only when every check passed.

var failures := 0
var checks := 0

func check(cond: bool, msg: String) -> void:
	checks += 1
	if cond:
		print("SMOKE: ok   ", msg)
	else:
		failures += 1
		printerr("SMOKE: FAIL ", msg)

func find_mesh(n: Node):
	if n is MeshInstance3D:
		return n
	for c in n.get_children():
		var r = find_mesh(c)
		if r != null:
			return r
	return null

func approx(a: float, b: float) -> bool:
	return absf(a - b) < 0.001

func _init() -> void:
	print("SMOKE: engine version ", Engine.get_version_info().get("string", "?"))

	# 1. classes registered by the modules
	var classes := ["VoxelLibrary", "VoxelWorld", "EventBus", "SaveSystem", "DebugConsole", "NodePool", "TimeManager",
			"AttributeSet", "EditableMesh", "MeshPainter", "ModelHtmlExporter", "CutsceneClip", "CutsceneTimeline",
			"CutscenePlayer", "PerformanceMonitor", "InputRecorder", "RewindRecorder", "DebugOverlay",
			"SimulationClock", "SimulationController"]
	for c in classes:
		check(ClassDB.class_exists(c), "class %s is registered" % c)
	for s in ["EventBus", "SaveSystem", "DebugConsole", "SimulationController"]:
		check(Engine.has_singleton(s), "singleton %s exists" % s)

	# 2. a few of the classes actually work
	if ClassDB.class_exists("EventBus"):
		var obj = ClassDB.instantiate("NodePool")
		check(obj != null, "NodePool can be instantiated")
		if obj != null and obj is Node:
			obj.free()
	if ClassDB.class_exists("EditableMesh"):
		var em = ClassDB.instantiate("EditableMesh")
		check(em != null, "EditableMesh can be instantiated")

	# 3. imported files
	var expected = JSON.parse_string(FileAccess.get_file_as_string("res://expected.json"))
	check(expected is Dictionary, "res://expected.json was read")
	if expected is Dictionary:
		for file_name in expected:
			var want: Dictionary = expected[file_name]
			var res = load("res://" + file_name)
			check(res is PackedScene, "%s imported as a PackedScene" % file_name)
			if not (res is PackedScene):
				continue
			var root: Node = (res as PackedScene).instantiate()
			check(root is Node3D, "%s root is a Node3D" % file_name)
			var mi = find_mesh(root)
			check(mi != null, "%s contains a MeshInstance3D" % file_name)
			if mi != null and mi.mesh != null:
				var mesh: Mesh = mi.mesh
				check(mesh.get_surface_count() == 1, "%s has one surface" % file_name)
				var arrays = mesh.surface_get_arrays(0)
				var idx = arrays[Mesh.ARRAY_INDEX]
				var tris: int = (idx.size() / 3) if idx != null else (arrays[Mesh.ARRAY_VERTEX].size() / 3)
				check(tris == int(want["triangles"]), "%s triangles: %d (expected %d)" % [file_name, tris, int(want["triangles"])])
				var aabb := mesh.get_aabb()
				var mn: Array = want["min"]
				var mx: Array = want["max"]
				var ok := approx(aabb.position.x, mn[0]) and approx(aabb.position.y, mn[1]) and approx(aabb.position.z, mn[2]) \
						and approx(aabb.end.x, mx[0]) and approx(aabb.end.y, mx[1]) and approx(aabb.end.z, mx[2])
				check(ok, "%s bounds %s (expected min %s max %s)" % [file_name, aabb, mn, mx])
				var has_col: bool = arrays[Mesh.ARRAY_COLOR] != null and (arrays[Mesh.ARRAY_COLOR] as PackedColorArray).size() > 0
				check(has_col == bool(want["has_colors"]), "%s vertex colors present = %s (expected %s)" % [file_name, has_col, want["has_colors"]])
			root.free()

	print("SMOKE: RESULT %s (%d checks, %d failed)" % ["PASS" if failures == 0 else "FAIL", checks, failures])
	quit(0 if failures == 0 else 1)
