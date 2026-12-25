# Working handoff: motor in motor_suites

Snapshot for resuming engine work, not a backlog or authorization to edit.
Read [AGENTS.md](AGENTS.md) first. Check the current diff before relying on
this snapshot. Keep lasting rationale in [design decisions](docs/decisions.md).

## Checkout and scope

- At handoff: `motor_suites` main at `ad17de0`, engine submodule `motor` main
  at `c70b47d`. The parent pin matched the engine HEAD. The engine was clean
  before this note. From the parent recheck `git status -sb`,
  `git submodule status -- motor` and `git -C motor status -sb`.
- The parent had **both staged and unstaged** CMake and suite changes.
  `suite_voxel` and `suite_iso_surface` moved to `project_2014_and_beyond`.
  Their absence here is intentional. Do not restore them, reconcile the
  index or change the submodule pin as part of engine work.
- Use this checkout for engine work and the small examples below. Planet
  choreography belongs to `motor_demos`; isolated benchmarks and generated
  regression suites belong to `motor_ai_suites`. Check each consumer's own
  motor revision. The voxel project has its own AGENTS.md.
- Prefer small, reviewable steps motivated by a running example. Explain
  changes in German. No engine implementation is currently assigned.

## Resume with the two cubes

The last engine milestone was runtime clip mix modes and rest-relative TRS
mixing. Start at `motor_suites/suite_animation/01_animation.cpp` rather than
the full demo. The sample uses GL4 and `just_red`. From the parent, with
the existing VS 2026 x64 build configured:

```powershell
$b = "../_build/motor_suites.x64.vs2026"
cmake --build $b --config Debug --target 01_animation -- /m:4
& "$b/build/Debug/01_animation.exe"
```

This opens an interactive window. Coordinate visible runs with the author.
See [build checks](docs/build.md) before reconfiguring: CMake can write
generated headers into motor. No build is needed for this handoff.

**Source and asset checks at handoff.** The app's `import` moves the scene
root, start, merger, animations and cameras out of the scene item before
releasing it. The fixture is `suite_animation/working/01_animation/scene.gltf`
and its adjacent `scene.bin`. All four clips span 0 to 5 seconds.

- `appear` and `disappear` target only Cube.001 (scale 0 to 1 and 1 to 0).
  `rotate.left` and `rotate.right` target both cubes (rotation and scale).
  Only `rotate.right` supplies the animation extra `motor.mix_mode=additive`.
- [cgltf_module.cpp](format/gltf/cgltf_module.cpp) initializes every exported
  weight to 1. The sample calls `solo(0)` on startup. Clicking a clip name
  solos it again; use the weight sliders to combine clips. In `clips_ui`,
  weights use `set_and_exchange`; mode changes write the clip's input slot.
- **Suggested check:** pause at 1,250 ms, solo each rotation, then combine
  `appear` (Blend) and `rotate.right` (Additive), both at 1, others at 0.
  Both cubes should rotate; only Cube.001 should grow. Switch the rotation
  to Blend while paused: it now shares the base pose on Cube.001. Check
  again after scrubbing backward. This sequence was not rerun at handoff.

## Follow one pose

1. In the sample, `on_update` converts timeline milliseconds to seconds,
   schedules the start task on the pool and waits for `_pose_ready` from
   the imported merger before running `trafo_visitor`. A dirty mode input
   also schedules evaluation while paused. The merger joins tasks, not poses.
2. Follow [clip](scene/component/animation/animation_clip_node.hpp) -> tracks
   -> [TRS composer](wire/kit/trafo3_composer.hpp) per clip and target ->
   [mixer](scene/component/animation/weighted_mixer_node.hpp) per target.
   The clip publishes time, weight and mode. Normalized input maps onto
   the clip range; the seconds path uses ceil when converting to ms.
3. `weighted_mixer_node::mix` processes Blend before Additive. Absolute blend
   weights share the base; rest fills any deficit below 1. Additive layers
   use translation differences, post-multiplied local quaternion deltas
   and per-axis scale ratios relative to rest. A zero rest scale leaves
   that axis unchanged. Order within each pass still matters for rotations.
   Use motor interpolation. The mixer's `set_mix_mode` is a no-op here;
   change the clip's `mix_mode` slot instead.
4. Slot sheets own the slots; borrowed pointers are not extra references.
   See the sample's `on_shutdown` for separate releases of start, merger,
   clip nodes, weight outputs, cameras and root. See [ownership](docs/conventions.md)
   and [threading](docs/threading.md) before changing lifetimes or waits.

## Open checks, not new assignments

- **glTF STEP:** the scale STEP branch in the importer is disabled
  (`#if 0`, references #194 and #195). The rotation clips have two identical
  STEP scale keys, so this fixture cannot distinguish STEP from linear.
  Use unequal values and sample just before and at the second key.
- **Timing:** `suite_wire/06_time_trafo_node.cpp` samples
  [time_trafo_node::evaluate](wire/kit/time_trafo_node.hpp) directly in seconds.
  Check before start, exactly at start and at multiples of duration in both
  modes. Use `05_trigger_filter_node` for event-driven filters and
  `suite_animation/00_timed_state_machine.cpp` for deterministic scrub tests.
- **Graph debugging:** direct `execute()` skips the output exchange performed
  by [make_task_funk](wire/node/node.h). For propagation, test a scheduled
  graph. Scene attachment, `then()` dependencies and typed slot connections
  are separate. A viewer built from one start can omit a disconnected import.
  Check actual values after the join, not just names or drawn edges.
  See [wire](docs/wire.md) and [animation flow](docs/architecture.md).
