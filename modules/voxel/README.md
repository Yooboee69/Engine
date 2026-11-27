# voxel

Streaming, editable voxel terrain (`VoxelLibrary`, `VoxelWorld`).

```gdscript
extends Node3D

@onready var world: VoxelWorld = $VoxelWorld

func _ready():
    world.target_path = $Player.get_path()   # chunks stream in around this node
    world.start_generation()

func _unhandled_input(event):
    if event is InputEventMouseButton and event.pressed:
        var cam = get_viewport().get_camera_3d()
        var hit = world.raycast(cam.project_ray_origin(event.position), cam.project_ray_normal(event.position), 8.0)
        if hit.hit:
            if event.button_index == MOUSE_BUTTON_LEFT:
                world.set_voxel(hit.position, 0)                 # dig
            else:
                world.set_voxel(hit.position + hit.normal, 3)    # place a block
```

Save and load only the edited chunks (terrain is regenerated from the seed):

```gdscript
world.save_to_file("user://world.vxwd")
world.load_from_file("user://world.vxwd")
```

Performance notes: generation and meshing run on the main thread inside a per-frame budget
(`build_budget_msec`, default 5 ms). Lower it or `view_distance` on weak devices. There is no
greedy meshing or worker-thread meshing yet.

Verified: the engine-independent core (`voxel_core.h`) has standalone tests in `tests_standalone/`.
The engine-facing classes compile against the engine headers; a full engine build and run has not
been done.
