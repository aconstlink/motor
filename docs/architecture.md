# Finding your way around motor

Start with the [module overview](../README.md#project-structure). The paths
below are relative to the engine root, not the consuming application.

| Question | Where to start | What to trace |
| --- | --- | --- |
| Which callback runs? | `application/app.h`, `application/app.cpp` | Find the demo override and its dispatch site. Distinguish on_graphics from on_render, which receives a window ID and a graphics frontend. |
| Where does a draw request go? | `graphics/frontend/`, `graphics/render_engine.hpp`, `graphics/backend/` | Follow the same resource or command from submission to the selected backend. Check the window and context. |
| Why is a node skipped? | `scene/node/`, `scene/visitor/`, `scene/component/` | Follow traversal and visitor dispatch before investigating rendering. |
| Why is an input stale? | `wire/node/`, `wire/slot/`, `wire/manager.cpp` | Trace the producing output, the connection and the consuming input. Distinguish graph state from its visualization. |
| Who owns an allocation? | `memory/global.cpp`, `memory/manager/`, `memory/allocator.hpp` | Follow allocation and release, including outstanding observers and queued work. |
| Why is a task waiting? | `concurrent/task/`, `concurrent/scheduler.cpp`, `concurrent/thread_pool.hpp` | Inspect dependencies, scheduling and completion separately. |

These are investigation paths, not guarantees about call order or ownership.
For a deeper subsystem note, document one concrete call path, the invariants
it relies on and a way to reproduce the behavior. Link it here when needed.
