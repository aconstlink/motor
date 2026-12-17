# Tools: from graph to pixels

**Source trace at `f9934c9`.** Start in [app.cpp](../application/app.cpp)
for the per-window `on_tool` call and [the frontend](../tool/imgui/imgui.cpp)
for ImGui draw data. Separate the state of the inspected system, the
widget's cached representation and the renderer that displays it.

## What the wire graph actually shows

- [graph_view_wire::build](../tool/imgui/graph_view_wire.cpp) walks tiers
  from the supplied start node. The adapter maps node pointers to viewer
  IDs and stores links between IDs. Titles may repeat across imports.
  **Missing node:** inspect the import and execution edges first.
  **Visible node, stale value:** inspect the [actual slots and flags](wire.md).
  The view is neither an inventory of all imports nor a trace of execution.
- [graph_viewer::add_node](../tool/imgui/graph_viewer.cpp) stores the
  rectangle in canvas units and can reuse free indices. Keep that ID for
  drawing, not as permanent model identity. `begin` handles interaction;
  `draw_link` uses current rectangles. Re-adding nodes every frame loses
  the relationship between the initial layout and a user's drag.
- `visualize` draws stored links first and nodes second. When replacing
  the graph, `graph_view_wire::clear(gv)` clears both adapter and viewer.
  Rebuild from the intended root after a topology change. Clearing only
  the viewer leaves cached IDs in the adapter.

## Canvas and timeline use different scales

[canvas_2d](../tool/imgui/canvas_2d.cpp) converts around the center of the
available region, flips Y and applies zoom. `begin` samples the world point
under the cursor before and after changing zoom, then adds the difference
to the world center. `focus_via_dims` needs a nonempty region and uses
the smaller of the two padded axis fits. `measure_text_size` takes the
layout font height, not a pre-zoomed pixel height.

[timeline](../tool/imgui/timeline.cpp) instead uses integer milliseconds
**per pixel**. `milli_to_pixel` truncates. Check the last pixel separately:
it maps to `max_milli`, which need not be a multiple of the zoom. Tick
positions, hover time and the cycle range are useful breakpoints.

For a paused seek, follow `ti.cur_milli` back to `_cur_time` after the
timeline in [on_tool](../demo/the_app/on_tool.cpp). The player can still
reset it. Then check the next [on_update](../demo/the_app/the_app.cpp)
and the time returned by the scene manager. Do not equate pausing time
advancement with ignoring a new absolute time from the user.

## Texture IDs select variable sets

In [frontend::render](../tool/imgui/imgui.cpp), texture creation associates
the image with `BackendUserData`. `texture(image->name())` looks up or
creates the variable set for `u_tex`. The returned ID goes into `SetTexID`.
The draw uses `pcmd->GetTexID()` as `rd.varset`, **not** a native texture
handle or an index into `_images`. Follow creation, updates and deferred
destruction separately. See [graphics](graphics.md) for the draw path.

**Suggested checks, not observed results:** drag a node, zoom over its
title and verify that the same world point stays under the cursor and the
node's world width stays fixed. If glyphs turn into the wrong image,
compare texture requests, image names and the selected variable set in
that window before assuming a new ID is a bug. If only the edges vanish,
inspect the draw command's clip rectangle and the Y conversion to scissor
coordinates.
