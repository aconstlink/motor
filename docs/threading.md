# Threading and lifetimes

**Source-confirmed at `ea284e9`.** The app update thread, platform loop,
task schedulers and backend support threads are distinct. A callback name
alone does not identify a synchronization point.

## A frame on desktop

[carrier::exec](../application/carrier.cpp) starts the app update thread,
runs platform `on_exec` on the calling thread, then joins the update thread
before global teardown. See the [Win32](../platform/application/win32/win32_carrier.cpp)
and [Xlib](../platform/application/xlib/xlib_carrier.cpp) loops for the
actual consumers of render commands.

1. The update thread runs app initialization, [carrier_update](../application/app.cpp)
   repeatedly, then retries carrier shutdown until complete. Window events,
   device, update, audio, profiling and rendering have separate dispatch checks.
   Fixed-step `on_update` can run zero or several times per render interval.
2. On a render pass, `on_graphics` runs once for shared preparation. For each
   eligible window the app checks `enter_frame()`. On the gen4 path it calls
   `on_first_frame` when applicable, `on_render`, then optionally `on_tool`.
   The closing path calls `on_last_frame` instead. Each window has its own
   frontend. `on_frame_done` follows the loop, not backend completion.
3. [frontend::render](../graphics/frontend/gen4/frontend.hpp) records a
   `prepare_render` command and a separate draw command. [render_engine](../graphics/render_engine.hpp)
   marks `send_update` and `send_execute` **not thread-safe**. Record from
   one producer between frame entry and exit. The mutex around readiness does
   not serialize writers or make a sequence of state changes atomic.
4. `leave_frame` publishes work. On the consumer, `execute_prepare` runs the
   update commands, commits the snapshot, then swaps buffers. The producer
   can prepare another frame while `execute` drains the previous draw list.
   Trace a borrowed resource until its **last queued use**, not just the end
   of `on_render`.
5. `frontend::fence` queues callbacks for **both** `update` and `execute`.
   The cancellation handlers also invoke them (`force_clear`). They are CPU
   queue notifications, not a GPU fence or proof of a successful draw.

The [GL4](../platform/graphics/gl4/gl4_support_thread.hpp) and
[D3D11](../platform/graphics/d3d11/d3d11_support_thread.hpp) support threads
are separate from this recording path. Do not assume [datas](../platform/graphics/datas.hpp)
serializes access: the ordinary `access` paths validate IDs and call through
without taking a per-entry lock. Establish ownership or external synchronization
before benchmarking concurrent reads and writes.

## Tasks and wire

[global::schedule](../concurrent/global.cpp) routes `pool` to the
[thread pool](../concurrent/thread_pool.hpp) and `loose` to the
[loose scheduler](../concurrent/task/loose_thread_scheduler.hpp).
The desktop platform loops call `global::update` to pump loose work. The
loose scheduler launches ready work via `std::async` and waits for outstanding
futures during deinitialization. A standalone harness cannot rely on a platform
pump that it never started.

[task::will_execute](../concurrent/task/task.hpp) decrements the pending
predecessor count. Execution waits for the last arrival; the count is reset
from the incoming edges for reuse. Schedule the entry, not every branch.
A missing predecessor can stall a join even if all slot values look correct.
Before rewiring, rescheduling or destroying nodes, establish completion of
**all affected branches**. An [inode](../wire/node/node.cpp) waits for its
own task during destruction; this is not a graph-wide barrier.

## Demo scene lifecycle

[the_app](../demo/the_app/the_app.cpp) passes demo time to
[scene_manager::on_scene_update](../demo/scene/scene_manager.cpp) and takes
the returned time. The manager considers the current and next scenes. During
overlap it can move time back by `set_back` while the next scene loads.
This is distinct from a user seek or a clip loop.

- [Scene state](../demo/scene/scene_manager.h) has three fields: `ss` for
  scene work and `gfx_dbg` / `gfx_prod` for the two render paths. Check all
  three when only one view works.
- Initialization moves `ss` from `raw` through `in_transit` to `init` via a
  loose task. Scene render init/release callbacks receive a completion
  function. For an inactive initialized scene, normal update schedules
  `on_release` only once **both** graphics states are `raw`.
- `on_shutdown` is a separate path. A wait at global scheduler teardown
  does not itself protect scene data released earlier.

### Open checks, not reproduced failures

- **Reload/close:** tasks capture the manager and write plain state fields.
  Verify the ordering of reads, completion callbacks and destruction under
  delayed loading. [stalled_scene](../demo/scene/stalled_scene.hpp) supplies
  deliberate delays. Log scene index, thread, time and the three states.
- **Transition inputs:** the current-scene block assigns `sud.kicks`, the
  overlapping next-scene block does not. Check whether a consumer reads it
  during that interval before attributing an observed crash to this difference.
- **Planet synchronization:** in the consumer `00_demo/scenes/01_scene_planet.h`,
  stage 1 schedules pool work; stage 2 polls atomic `_update_sync`. The
  notification is connected to the main import's merger. Trace the satellite
  mergers and end node before treating that notification, or return from
  `on_update`, as proof that all satellite work has finished.
