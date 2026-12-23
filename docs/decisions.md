# Design decisions

These notes record **author-confirmed choices**. The initial notes date from
2026-12-17. Links show the relevant code or policy. See [architecture](architecture.md)
for current behavior and [threading](threading.md) for open checks. Keep
proposals separate until the author confirms them.

## AI assistance and test isolation

The [AI policy](../README.md#ai-usage) calls this approach **agentic coding**.
The author owns the architecture, interfaces and acceptance of engine changes.
An agent can implement and test a small, self-contained feature within an
explicitly agreed scope. The author reviews the code and the evidence that
it works. Keeping each change small makes it practical to understand and
maintain the result.

Keep AI-generated test applications in `motor_ai_suites`, separate from
production code and the hand-written `motor_suites`. Permission to write a
test does not authorize an engine change. See [AGENTS.md](../AGENTS.md#scope-of-assistance)
for the approval and review procedure.

## A reusable demo layer, not a second application framework

Several scenes need the same player, timeline, loading and scene transitions.
Keep these in [motor::demo](../demo/CMakeLists.txt) above the application
layer. The consuming demo supplies assets, scene registrations and choreography.
This avoids copying managers between demos or imposing a demo timeline on
every application. Revisit the boundary when a second consumer needs the
same behavior independently of demo playback.

## Scene structure and signal processing are different jobs

Attach the imported satellite to an animated orbit in the scene graph. Keep
object selection, attachment and clip selection in the consumer. Use small
wire nodes for time, triggers, track evaluation and composition instead of
making a filter traverse or manage the scene. The [viewer](../tool/imgui/graph_view_wire.cpp)
helps inspect execution; it is not the source of truth for connectivity.
Revisit a common controller only when multiple scenes share concrete policy.

## Push outputs, let consumers acknowledge inputs

Publish changed outputs after [node evaluation](../wire/node/node.h) rather
than implicitly pulling and clearing every input before calling the user's
function. A consumer may need to know what changed before deciding whether
to recompute. One input's acknowledgement must not consume another's change.
Revisit synchronization before moving active graph edits or live inspection
across update boundaries.

## Author motion once, control its timing in motor

An animation can affect many objects without a skeleton. Keep keyframes
in Blender where useful, with one [clip](../scene/component/animation/animation_clip_node.hpp)
driving tracks and weights. Compose TRS per target and clip, then mix per
target. A normalized time input avoids a dedicated range-conversion filter
for every clip. Procedural rotations remain valid input. A kick layered on
a rotating ring is a different intent from blending between two poses.
Revisit [mixing semantics](../scene/component/animation/weighted_mixer_node.hpp)
before generalizing to arbitrary rest poses, scale layers or skeletal animation.

## Treat timed transitions as states

Appearing and disappearing have their own durations, just like visible.
Keep [timed_state_machine](../core/timed_state_machine.hpp) independent of
wire slots. The caller supplies time and chooses an edge on leave or abort;
the machine handles elapsed boundaries. Replaying a deterministic sequence
avoids storing the complete transition history. Revisit if exact rewind must
also reproduce external events, random decisions or non-repeatable effects.

## Start with one coarse box

Use a [coarse AABB](../scene/component/bounds_component.hpp) for scene
queries and aggregate it during transform traversal. This lets culling and
camera fitting share the result without maintaining both a sphere and a box
on every node. Revisit tighter volumes or separate static/dynamic updates
when measured false positives or traversal cost justify them.

## Not established by these decisions

An execution graph does not promise safe editing while tasks run. A second
glTF import is not a general deep clone with shared resources. Neither a
graph-wide bypass mechanism nor exact Blender NLA parity should be assumed.
Check the relevant revision and caller before relying on any of these.
