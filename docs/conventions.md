# Editing and ownership conventions

- Match the surrounding C++20 code, motor aliases and API/export macros.
  Check the module's `typedefs.h`, `api.h` and CMake target before changing
  a public header. Preserve public dependencies and shared/static linkage.
- Use the repository `.clang-format` for touched code only. Avoid unrelated
  formatting, renames, abstractions and opportunistic refactoring.
- Distinguish motor's CMake wrappers from upstream sources. Do not patch
  vendors or change pinned commits unless specifically requested.

## Count references, not pointer variables

**Source-confirmed at `ea284e9`.** [Typedefs](../base/macros/typedef.h)
expand both `*_ptr_t` and `*_mtr_t` to raw pointers. `*_mtr_safe_t` is
[mtr_safe](../base/mtr_ownership.hpp), a transfer tag, **not RAII**.
Copying it copies the address; destruction and overwriting it do not release
anything. Its current `operator=(nullptr)` does not even clear the address.

| Operation | Effect on managed references |
| --- | --- |
| `motor::shared(value)` | Create a managed object with one reference. |
| `motor::share(p)` | Retain another reference to an existing managed address. Not for a stack object, embedded member or arbitrary allocation. |
| `motor::move(p)` on a raw pointer lvalue | Transfer the existing reference and null the source. `std::move` alone does not clear a raw pointer. |
| `motor::share_unsafe(p)` | Wrap the address without retaining it. Identify which existing reference is being handed over. |
| `motor::release(motor::move(p))` | Give up one owned reference; the last release destroys the object. Not for a borrow. |

Trace [memory/global.h](../memory/global.h) through the
[manager](../memory/manager/manager.cpp). `mtr_release_guard` is a separate
scope guard. For a failed share, compare the exact address with the allocation
and its last release. Do not silence a failed lookup with `share_unsafe`.

Names are hints, not proof. In [animation_clip_node](../scene/component/animation/animation_clip_node.hpp),
`borrow_weight_is()` returns the cached address; `get_weight_is()` calls
`motor::share`. A freshly allocated slot is handed to the [sheet](../wire/slot/sheet.hpp)
via `share_unsafe`. The cached member is not a second owner. Sheet clearing
releases stored references and by default disconnects them first.

## Example: an exchangeable satellite

The consumer `motor_demos/00_demo/scenes/01_scene_planet.h` keeps an imported
root while attaching it temporarily to an orbit. For a successful attachment:

| Step | References accounted for in this example |
| --- | --- |
| Load | The satellite record owns the root. |
| `parent->add_child(motor::share(root))` | The record keeps its reference; the group receives one more. |
| `parent->detach(root)` | The parent link is cleared and the entry erased. No decrement yet. |
| `motor::release(motor::share_unsafe(root))` | Balance the detached group reference **once**, preserving the record's pointer. |
| Unload | Release the record's own root and its separately held animation resources. |

[Group destruction](../scene/node/group.cpp) releases children still present.
Do not balance the parent reference twice. Check return values: a failed
`add_child` or `detach` is not the successful transfer above. For permanent
attachment, [loader::from_gltf](../demo/scene/loader.hpp) instead moves the
imported root into its wrapper.

## Unloading an import

1. Stop new submissions and establish [completion](threading.md) for tasks
   and queued commands that still use the old objects. A lambda capturing a
   raw pointer or `this` does not retain the target.
2. Separate temporary detachment from final teardown.
   [inode::disconnect(other)](../wire/node/node.cpp) targets a neighbor;
   `disconnect()` removes all incident execution edges. Neither edits the
   typed slot connections. [motor::wire::release](../wire/release.hpp)
   disconnects the passed node or slot before releasing it, affecting other
   users too. Plain `motor::release` gives up a reference without requesting
   that topology change. Do not dismantle a reusable subgraph to hide it.
3. Audit each owner. The loader moves the root, start, merger, camera sequence
   references and animation records out of [scene_item](../format/future_items.hpp)
   before calling `ret_item->release()` and releasing the item itself.
   The item's `release()` does not iterate `animations`. Clearing a vector of
   raw `animation_data` fields does not release its `node` and `weight`.
   Check both the main import and every satellite, including detached ones.
4. Repeat attach, detach, reload and shutdown. Compare
   `motor::memory::global::dump_to_std()` at the same teardown point. Follow
   each surviving allocation to its last holder; a byte total alone cannot
   identify a leaked slot.
