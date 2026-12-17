# I/O and format: why did this asset not load?

**Source trace at `f9934c9`.** Distinguish the logical location, bytes,
decoded item and live scene. A monitor event is not a successful reload.

## Resolve the name before debugging the decoder

1. [location::as_path](../io/location.hpp) treats dots before the final
   extension as path separators. `scene_1.scene.gltf` becomes
   `./scene_1/scene.gltf`. `extension(false)` gives `gltf`. Compare both
   representations; a filename with extra dots need not round-trip.
2. [database::load](../io/database.cpp) looks up a file record. Use
   `database::dump_to_std` to check what was indexed and confirm the base,
   working directory and database name passed to `init`. An offset of
   `uint64_t(-2)` selects the loose working file. Packed records use an
   offset and size in the `.mdb` file. A missing location returns an
   empty cache access, before any decoder sees bytes.
3. [Default registration](../format/global.cpp) installs module factories.
   [module_registry::import_from](../format/module_registry.hpp) matches
   extension **and** format string (empty for the short overload). No
   factory can yield a deferred `status_item`. A valid future is not proof
   of a successful import. Check the concrete [item](../format/future_items.hpp).
4. [cgltf_module::import_from](../format/gltf/cgltf_module.cpp) runs via
   `std::launch::async`. It loads the document and supplies a custom read
   callback for external buffers. Inspect the callback's `new_loc` built
   from `sub_location(-2)` and `from_path(path)`. A valid JSON document
   does not establish that the matching `.bin` was found. The `base_name`
   property prefixes resources, not the database lookup.
5. [loader::from_gltf](../demo/scene/loader.hpp) immediately waits for the
   result. Identify the calling thread before calling this path nonblocking.
   Follow [ownership after import](conventions.md) separately from byte I/O.

## Completion and ownership

- The low-level [handle](../io/handle.hpp) is move-only.
  `wait_for_operation` moves the handle into [system](../io/system.cpp),
  which gets the future, invokes the load callback, frees the buffer and
  recycles the item. Copy bytes inside the callback if needed later. For
  `store`, the worker captures the source pointer, not a deep copy. Keep the
  source storage alive and unchanged through completion.
- A [database cache access](../io/database.h) refers to a record, not an
  independent future per caller. `load` checks for a pending operation
  under the record lock **before** checking `reload`. The successful read
  path in `record_cache::wait_for_operation` uses a temporary guard and
  still has a cache-population TODO. Do not promise durable caching,
  identical results for concurrent waiters or that reload cancels a read.
- [monitor::trigger_changed](../io/monitor.hpp) queues notifications.
  `for_each_and_swap` moves pending entries under its mutex and calls the
  consumer afterwards. The consumer decides when to replace resources.
  Keep file-specific and whole-database `attach` / `detach` paths distinct.

## Open checks, not observed failures

- For stale assets, compare a first load, a second completed load and a
  reload while a read is pending. Record the wait result, whether the
  callback ran and the byte count; do not retain its buffer.
- For callbacks after detachment, inspect the record stored in the database
  as well as the local record used by `detach(loc, mon)`. Verify delivery
  after draining already queued notifications before claiming a stale
  subscription. Hold an independent monitor reference during this check.
- For failure-only leaks, compare registry, property sheet and item ownership
  on missing factory, missing document and missing buffer paths. Check the
  lifetime of arguments captured by reference in deferred error callbacks.
