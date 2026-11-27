# game_framework

Small, dependable building blocks for game code.

| Class | What it does |
|---|---|
| `EventBus` (singleton) | Global publish/subscribe messages: `EventBus.publish(&"player_died", [pos])` |
| `SaveSystem` (singleton) | Crash-safe save slots with metadata, backups and checksums |
| `DebugConsole` (singleton) | Text commands (`god true`, `spawn zombie 5`); wire to your own LineEdit |
| `NodePool` | Reuse bullets, enemies, particles instead of creating/freeing them |
| `TimeManager` | Slow motion and hit-stop that restore time automatically |
| `AttributeSet` | Stats with stacking buffs/debuffs, ranges and timed modifiers |

```gdscript
# Save / load
SaveSystem.save_slot("slot 1", {"hp": 80, "pos": Vector3(1, 2, 3)}, {"level": "Forest"})
var data = SaveSystem.load_slot("slot 1")
if SaveSystem.get_last_error() != OK:
    push_warning(SaveSystem.get_last_error_message())

# Stats
var stats = AttributeSet.new()
stats.set_base(&"speed", 5.0)
stats.add_modifier(&"speed", &"boots", AttributeSet.MODIFIER_PERCENT_ADD, 0.2)
stats.add_modifier(&"speed", &"haste", AttributeSet.MODIFIER_MULTIPLY, 1.5, 4.0)  # lasts 4 s

# Game feel
$TimeManager.hit_stop(0.06)
$TimeManager.slow_motion(0.25, 1.5, 0.5)
```

Verified: `framework_core.h` (slot-name sanitising, save container, console tokenizer, stat math,
time easing) has standalone tests in `tests_standalone/`. The engine-facing classes compile against
the engine headers; a full engine build and run has not been done.
