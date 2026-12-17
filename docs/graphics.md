# Graphics: trace one draw

**Source trace at `f9934c9`.** Start with one window, pass, node and draw
ordinal. The [frame timeline](threading.md) explains who records and who
executes. This page follows the data across that boundary.

## Which object is ready?

A window ID, backend ID (`bid`), backend object ID (`oid`), geometry link,
pass ID and variable-set index have different scopes. [graphics::object](../graphics/object.cpp)
stores state and results per backend. `is_ready(bid)` checks one entry;
`is_ready()` requires at least one entry and **all recorded entries** ready.
Use `fe->decode(obj)` to inspect a particular frontend. One ready window
does not establish that the other has configured the object.

### MSL source, compilation and integration

1. [gfx::msl_manager](../gfx/manager/msl_manager.cpp) accepts a location
   or supplied source. Its worker drains requests and creates or updates
   named MSL objects. The `completion_stage::msl_reload` callback runs
   there, even on first creation. This reports source processing, not a
   compiled shader. Check the in-transit branch when reloads arrive rapidly.
2. `on_render_init` / `on_render` submit configuration to a frontend.
   `on_frame_done` clears pending configure/release lists. [Frontend configuration](../graphics/frontend/gen4/frontend.hpp)
   marks the object in transit. Both desktop MSL backend paths can return
   `in_transit` and delegate work to a support thread.
3. Follow `construct_shader_from_msl_data_st` in the
   [GL4](../platform/graphics/gl4/gl4_independent.h) or
   [D3D11](../platform/graphics/d3d11/d3d11_independent.h) implementation.
   Inspect parser output, registered symbols, [dependency resolution](../msl/dependency_resolver.hpp)
   and `res.missing` before debugging generated GLSL/HLSL. For depth
   differences see [raster output vs. stream-out](architecture.md#import-and-rendering-details).
4. Follow the support thread's backward message to backend integration.
   The manager's `on_update` tests aggregate readiness and dispatches
   configuration callbacks for fresh or already-ready objects. Check which
   callbacks were registered and when. A newly attached scene was not
   necessarily traversed by an earlier shader setup callback.

**Lifetime check:** manager callbacks can run while its lock is held.
Inspect the specific overload and lock scope before re-entering the manager.
A callback argument is not proof of an owned reference.

## From material to variable set

- [add_msl_to_set_visitor](../scene/visitor/graphics/add_msl_to_set_visitor.hpp)
  looks for an MSL set component. A new entry links the geometry name,
  clones missing material defaults into a new variable set, runs the
  initializer, then stores the set index. The existing-entry path calls
  `set_msl_and_link` and the initializer instead. Changing the source
  material later is not a live wire connection.
- [render_visitor](../scene/visitor/graphics/render_visitor.cpp) selects
  an MSL component by set ID. With the sentinel render-data ID `size_t(-1)`
  it uses the base set. Otherwise [msl_component::render_update](../scene/component/graphics/msl_component.cpp)
  updates the requested subset and camera, and returns the actual variable-set
  index. [light_pass_render_visitor](../scene/visitor/graphics/light_pass_render_visitor.cpp)
  uses that returned index too. Compare `detail.geo` and `detail.varset`,
  not just the input render ID.
- On compilation changes, inspect `update_bindings` and the rebuilt
  [render data sets](../scene/component/graphics/render_data_set.hpp).
  Trace [wire and property bridges](wire.md) if a CPU value is correct
  but the selected shader variable is stale.

## Where the draw can disappear

The [frontend](../graphics/frontend/gen4/frontend.hpp) records
`prepare_render(object, detail)` and `render(detail)` into separate queues.
Both desktop backends track prepared draws **by ordinal**. Even an invalid
request can reserve a non-ready entry. At execution, `not_prepared` is a
reason to inspect the earlier prepare and snapshot, not only the draw call.

| Backend | During preparation | During `commit_frame_snapshot` |
| --- | --- | --- |
| [GL4](../platform/graphics/gl4/gl4.cpp) | Check link status, variable-set connectivity/hash and geometry. | Resolve variable memory and run `update_variables` for ready entries. Its result determines draw readiness. |
| [D3D11](../platform/graphics/d3d11/d3d11.cpp) | Update the geometry link and call `update_render_object` for the chosen set. | The active branch relies on constant-buffer updates already made during preparation. |

**Suggested probes, not benchmark results:** give two passes distinct camera
matrices and variable sets, then compare the resolved indices and values
at prepare, snapshot and execution. Check state push/pop and framebuffer
use/unuse in the same window. For feedback, separate
[`feed_from_streamout` from `use_streamout_count`](../graphics/backend/gen4/backend.h):
consuming captured vertices and drawing ordinary geometry with a captured
count are different paths. Inspect the active branch before claiming that
the CPU never waits for a query.
