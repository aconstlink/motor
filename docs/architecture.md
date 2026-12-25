# Finding your way around motor

Start with the [module overview](../README.md#project-structure). Paths are
relative to motor unless labelled as a consumer. These are **source observations**
at `ea284e9`, not promises about later revisions. For callback order and queues
see [threading](threading.md); for release paths see [ownership](conventions.md).

## Three independent connections

An imported object can render but never animate. Check these three relationships
separately, using the identity of the import and node, not just a clip name.

| Relationship | What it establishes | What it does not do |
| --- | --- | --- |
| Scene parent and child, [group](../scene/node/group.cpp) | Reachability by visitors and transform inheritance | Schedule the imported animation |
| Wire `a->then(b)`, [inode](../wire/node/node.cpp) | Node adjacency and a task dependency | Connect a time, pose or weight slot |
| Typed output to input, [slots](../wire/slot/) | A route for values | Ensure the producer runs before the consumer |

[graph_view_wire::build](../tool/imgui/graph_view_wire.cpp) builds tiers from
one start node. Rebuild after changing topology. A disconnected import can be
absent entirely; a similarly named clip in another import can still be visible.
A drawn link is not evidence that the desired value arrived. See the
[viewer rebuild path](tools.md#what-the-wire-graph-actually-shows).

### One wire evaluation

1. The task created by [make_task_funk](../wire/node/node.h) calls `execute()`,
   then `outputs().exchange()`. Calling `execute()` directly skips that wrapper.
2. [output_slot](../wire/slot/output_slot.h) marks even a repeated `set_value`
   dirty. Exchange pushes to all connected inputs and clears the output flag.
   `set_and_exchange` publishes immediately, useful for app-owned outputs
   outside a node's output sheet.
3. [input_slot](../wire/slot/input_slot.h) has one source. Connecting a new
   compatible output replaces the old one and copies the current value even
   if the producer is clean. This does not rewire task dependencies.
4. A push marks an input dirty even for a repeated value. `get_value()` and
   `pull_data()` do not acknowledge the input. Inspect `has_changed()` and
   use `get_value_and_reset()` when consuming a change. Each input has its
   own flag. Some nodes still explicitly pull; the mixer is an example.
   See the [push and pull table](wire.md#push-is-not-the-same-operation-as-pull)
   before interpreting a clean flag.

## From Blender to a world transform

[loader::from_gltf](../demo/scene/loader.hpp) supplies `base_name` for resource
naming and waits on the import future. [cgltf_module](../format/gltf/cgltf_module.cpp)
builds a scene hierarchy **and** an animation graph. The returned scene root,
start, merger and named animation records have separate lifetimes. Two files
can both contain `satellite.rotate`. Resolve it in the intended import.

- **Execution:** start -> clip -> channel tracks -> TRS composers -> mixers ->
  merger. The merger is a task join, not a pose blender. Without animations
  there is a direct start-to-merger path.
- **Data:** one [clip](../scene/component/animation/animation_clip_node.hpp)
  per glTF animation publishes time to tracks and weight and mix mode to the
  affected mixers.
  Multiple objects can share the clip. Channels targeting the same transform
  in that clip share a [composer](../wire/kit/trafo3_composer.hpp). Other
  clips get separate composers for that transform.
- **Rest:** the importer seeds missing channels from the target node's TRS
  and sets the mixer's rest pose. The mixer supplies a complete local pose.
  Check the exported node scale as well as the keys. Weight zero is not a
  visibility switch.
- **Weights:** the export-to-caller loop initializes **every** animation
  weight to 1, despite the preceding first-clip special case. Select the
  desired weights explicitly. The animation extra `motor.mix_mode` initializes
  the clip's `mix_mode` slot to `blend` (default) or `additive`.
- **Mixing:** [weighted_mixer_node::mix](../scene/component/animation/weighted_mixer_node.hpp)
  first sums the absolute `blend` weights per target. The rest pose contributes
  `max(0, 1 - sum)`. Each nonzero blend uses `weight / accumulated_weight`
  including the rest weight and the current layer. Translation and scale are
  weighted averages. Rotation uses motor's pairwise SLERP, so three or more
  contributing rotations can still depend on insertion order.
  Then `additive` uses its own weights outside that sum, in insertion order.
  Each layer interpolates from identity to its local change from rest:
  add the translation difference, post-multiply by the rotation delta
  (`conjugate(rest) * sample` for unit quaternions), and multiply by the
  per-axis scale ratio (`sample / rest`). A zero rest scale leaves that axis
  unchanged. Channels seeded with the rest pose contribute no change.

[trafo_visitor](../scene/visitor/trafo_visitor.cpp) composes `parent * local`,
updates computed transforms and propagates world data to components. Imported
geometry has local [coarse bounds](../scene/component/bounds_component.hpp).
The visitor transforms them and merges world AABBs back up the stack at
bounded groups. For camera fitting or culling, check the traversal and
`get_world_box()` before blaming the projection. A rotated world AABB can
legitimately be larger than the mesh.

## Three clocks in the planet demo

The consumer `motor_demos/00_demo/scenes/01_scene_planet.h` is an example,
not an engine default. It attaches a separately imported scene under an
animated orbit node. The state machine selects the satellite and clips;
the wire graph samples them.

| Owner | Time and boundary behavior |
| --- | --- |
| [timed_state_machine](../core/timed_state_machine.hpp) | `update(now, ...)` takes a timestamp in ms, not a delta. The demo passes scene-relative ms. `enter` notifies; the result of `leave` or `abort` selects the edge. |
| [trigger_filter_node](../wire/kit/trigger_filter_node.hpp) | `time` is the supplied clock, `time_rel` is since activation. The planet uses seconds. Expiration runs **before** retrigger and evaluation at elapsed >= duration. Retrigger records the sampled time, not an ideal period boundary. Negative duration skips expiration and passes 1 as the kernel duration; near-zero duration prevents activation. |
| Clip | `connect_time_is` selects one time source. With normalized seconds input, phase `p` maps to `begin + p * (end - begin)`, without clamping or looping. Seconds output is converted to ms with `ceil`. Direct ms input bypasses phase mapping. |

For a five-second orbit, a periodic phase is `fmod(t, 5) / 5` for nonnegative
seconds, not `fmod(t, 5)`. Check the clip range first. A filter that expires
exactly at its end need not emit a final sample of 1.

On forward jumps the state machine advances the entry time by the previous
duration and can traverse multiple distinct states in one update. A self-edge
advances the boundary but stops that pass without another `enter`. Seeking
before the current entry requests `abort`; a matched abort transition resets
the time origin to zero. The caller defines the recovery path. This is replay,
not undo. See [boundary checks](build.md) for a reproducible comparison.

## Import and rendering details

The [glTF importer](../format/gltf/cgltf_module.cpp) reads extras from
specific records. Inspect the exported JSON, not only the Blender UI.

| Location | Keys consumed |
| --- | --- |
| Animation | `motor.mix_mode`: `blend` or `additive`. |
| Light node and light data | `motor.cast_shadow` (boolean). Both are checked, node first. An explicit value on the light data wins. |
| Camera shot node | `motor.type` = `camera_shot`, `motor.seq_order` (sequence index), `motor.camera` (camera node name), `motor.seq_start` and `motor.seq_end` (seconds, converted to ms). |

For GL4/D3D11 depth differences, inspect generated HLSL before changing the
camera matrix. The [HLSL generator](../msl/generators/hlsl5_generator.cpp)
wraps a bound position with `__msl_raster_output__` only when the next stage
is the pixel shader. It applies `z = 0.5 * (z + w)` at the final vertex return
or geometry emission, not both. A [stream-out pipeline](../msl/generators/generator.cpp)
without a pixel shader does not receive this raster correction. Applying it
by hand in the same MSL path would convert depth twice. Inspect hand-written
backend shaders separately.
