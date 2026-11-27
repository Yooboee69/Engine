# cutscene

A video-editor style cutscene system: a **Cutscene** screen in the editor plus a runtime player.

1. Add a `CutscenePlayer` node to your scene (its parent is the default root for clip targets).
2. Open the **Cutscene** tab, pick the player and press **New Timeline**.
3. Select a node in the scene tree, then **Add Clip** to add: *Animate Property*, *Text / Subtitle*,
   *Audio*, *Camera Cut*, *Call Method* or *Play Animation*. Fill in the clip's values in the Inspector.
4. Drag clips to move them (they snap and never overlap), drag their edges to trim, click the ruler
   to move the playhead, **Split** / **Duplicate** / **Delete** / **Delete + Close Gap**.
   Keys: `S` split, `D` duplicate, `Del` delete, `Shift+Del` delete and close gap, `Space` play,
   Ctrl+wheel zoom. Every edit is undoable.
5. In game: `$CutscenePlayer.play()`; `finished` fires at the end; `skip_to_end()` lets players skip.

Previewing changes the open scene temporarily; **Stop** (or leaving the screen) restores it.

Under the hood a timeline compiles to a normal `Animation` run by an `AnimationPlayer`.

Verified: the editing rules (`timeline_core.h`: snapping, trim, split, duplicate, ripple delete, no
overlaps) have standalone tests including a 4000-step randomized stress test. All classes and the
editor screen compile against the engine headers. The editor UI has never been run or looked at -
expect to fix layout/behavior details on first launch.
