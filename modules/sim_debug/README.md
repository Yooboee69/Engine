# sim_debug — debugging and simulation tools

Tools for finding bugs in a running game. Everything here works in the game
process (the editor's *Run* button, a debug export, or the command line); none
of it does anything inside the editor itself.

| Class | What it does |
| --- | --- |
| `SimulationController` (singleton) | Pause, advance frame by frame, slow motion, and a handle to the tools below. |
| `PerformanceMonitor` | Frame time average, percentiles, jitter, spikes. Also adds graphs to the editor's **Debugger > Monitors** tab. |
| `DebugOverlay` | On-screen FPS, frame time graph, counters, pause / slow-motion / rewind state, watched values. |
| `InputRecorder` | Record player input and replay it, with a saved random seed. |
| `RewindRecorder` | Time-travel debugging: record chosen properties, pause, scrub back and forth. |
| `SimulationClock` | Fixed timestep clock for your own deterministic simulation. |

## Quick start

Turn the tools on for every debug run: **Project Settings > Debug > Voxel Engine > Overlay**
(`debug/voxel_engine/overlay`). *Hotkeys Only* starts them hidden, *Always Visible* shows the overlay.
Exported release builds never start them by themselves.

Default keys (change them on the `DebugOverlay` node):

| Key | Action |
| --- | --- |
| F3 | Show or hide the overlay |
| F6 | Pause / resume |
| F7 | Advance one frame while paused |
| F8 | Cycle time scale: 0.1, 0.25, 0.5, 1, 2, 4 |
| `[` / `]` | Step back / forward through rewind history (Shift = 10 steps) |

Or from a script:

```gdscript
func _ready():
    SimulationController.set_overlay_visible(true)

    var rewind = SimulationController.get_rewind_recorder()
    rewind.watch_node($Player, "global_position")
    rewind.watch_node($Player, "health")

func _unhandled_input(event):
    if event.is_action_pressed("ui_cancel"):
        SimulationController.toggle_pause()
```

## Rewind (time-travel) debugging

1. `watch_node(node, "property")` for everything the bug depends on.
2. Play until the bug happens, press F6 to pause.
3. Press `[` to go back. The watched properties are written back to the nodes.
4. `go_live()` returns to the newest state; `resume_here()` throws away the future and
   lets the game continue from the moment you scrubbed to.

It restores **only the properties you watch**. It is not a full save state: physics
velocities, timers and animation playback keep their current values.

## Record and replay input

```gdscript
var rec = SimulationController.get_input_recorder()
rec.start_recording()
# ... play ...
rec.stop_recording()
rec.save_to_file("user://bug_report.vxrp")

# Later, from the same starting state:
rec.load_from_file("user://bug_report.vxrp")
rec.start_playback()
```

Input is replayed at the same physics frame it was recorded in, and the global random
generator is re-seeded with the recorded seed. Code that depends on wall-clock time,
network data or your own unseeded generators can still differ. Recordings are checksummed;
a damaged file is rejected. Only plain event data is stored, never objects or scripts.

## Console commands

If the `DebugConsole` singleton (game_framework module) exists, these commands are added
when the tools start: `pause`, `step`, `slowmo`, `overlay`, `perf`, `record`, `stop_record`,
`replay`, `save_replay`, `load_replay`, `watch`, `scrub`, `go_live`, `resume_here`.

## Known limits

- Frame stepping counts rendered frames. A frame can hold zero, one or several physics ticks.
  For exact tick control use `SimulationClock` in your own loop.
- The `time_scale` is the engine-wide `Engine.time_scale`, also used by `TimeManager` and the
  `time_scale` console command. Do not run two of them at once.
- `PerformanceMonitor` custom monitors appear in the editor only for the first monitor node.

## Tests

`tests_standalone/test_debug_core.cpp` covers the engine-free logic (`debug_core.h`):

```
g++ -std=c++17 -fsanitize=address,undefined tests_standalone/test_debug_core.cpp -o /tmp/t && /tmp/t
```

The classes that talk to the engine (`SimulationController`, the recorders, the overlay) were
compile-checked against the engine headers but have not been run.
