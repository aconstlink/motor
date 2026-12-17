# Wire, properties and shader variables

**Source trace at `f9934c9`.** First separate [execution, data and scene
edges](architecture.md#three-independent-connections). The scheduler follows
tasks, not the names on pins. For an apparently missing update, trace one
value across the following boundaries.

## Push is not the same operation as pull

The normal [node task wrapper](../wire/node/node.h) runs the kernel before
exchanging its output sheet. For an already connected, initially clean pair:

| Operation | Producer | Consumer |
| --- | --- | --- |
| `out.set_value(x)` | Stores x and marks dirty | Unchanged until transfer |
| `in.exchange()` while producer is dirty | Reads without clearing the producer | Copies x but does **not** set the input's dirty flag |
| `out.exchange()` while dirty | Clears producer flag after fan-out | Calls `set_value` on each input, marking it dirty |
| `in.get_value_and_reset()` | Unchanged | Returns the stored value and clears this input's flag |

See [input_slot](../wire/slot/input_slot.h) and [output_slot](../wire/slot/output_slot.h).
`pull_data` uses input exchange; it neither publishes to siblings nor
acknowledges a previous push. A new valid connection forces an initial
copy and marks the input changed. Check both flags, the actual value and
the execution order. Reading a value in a debug view should not consume
the node's change notification.

## Which signal producer?

- [make_inout_node](../wire/kit/inout_node.hpp) wraps one typed input,
  output and lambda. Its named sheets own the slots. `get_output_slot()`
  returns a raw pointer type but calls `motor::share`. Account for that
  retained reference; use `output()` for direct access inside the kernel.
- [trigger_filter_node](../wire/kit/trigger_filter_node.hpp) shares one
  clock and trigger across several kernels. Signal, duration, active flag
  and output are per filter. `add_filter` reuses unused indices; an ID is
  local to the node, not a persistent ID across removal or reconstruction.
  Check the success flag from `get_signal_os` and account for its share.
- `trigger()` increments the input. `make_funk` checks **nonzero** once and
  clears it. Multiple calls before evaluation do not queue multiple kernel
  runs. An active filter ignores retriggers by default; `reset_on_trigger`
  records a new start signal and time. On that evaluation `time_rel` and
  `dt` start at zero. Expiration can clear the active flag without resetting
  the signal. Inspect both, especially for a held final value.
- The per-filter signal is published with `set_and_exchange` directly.
  Do not assume every filter output is enumerated by the generic output
  sheet. For duration, normalized time and rewind see [the three clocks](architecture.md#three-clocks-in-the-planet-demo).

## Similar names, different storage

| Type | Write and read path |
| --- | --- |
| [wire::variable](../wire/variable.hpp) | `set_value` writes the input. `update` consumes a changed input and publishes it. `get_value` reads the **output**. |
| [property_sheet](../property/property_sheet.hpp) | Keys are names with concrete property types. `add_property` rejects duplicates; `exchange_property` replaces. `set_value<T>` creates a missing entry but rejects an existing incompatible type. Check the return value. |
| [generic_property for an input slot](../property/generic_property.hpp) | `get` and `set` access the held input slot. A plain value property is not this binding. An upstream push may overwrite an edit. |
| [graphics::variable_set](../graphics/variable/variable_set.hpp) | Shader-facing values for a specific set. A matching name on a wire sheet does not itself establish a binding. |

[variable_update_visitor](../scene/visitor/variable_update_visitor.hpp)
dispatches component `sync_inputs` during traversal. This is separate from
executing the wire tasks. Follow the actual component override.

## Bridge direction is relative to the graphics set

- [Input bridge](../graphics/variable/wire_variable_input_bridge.hpp):
  `exchange` asks connected slots for data; `pull_data` runs binding
  functions; `exchange_and_push` combines the steps. Typed callbacks check
  `has_changed` and read `get_value`. They do not acknowledge the flag
  there. Inspect the producer's push and the initial binding as well.
- [Output bridge](../graphics/variable/wire_variable_output_bridge.hpp):
  `pull_data` copies graphics values into outputs. `exchange` publishes
  those outputs. `pull_and_exchange` combines both. Do not expect
  `pull_data` alone to notify all consumers.
- [msl_component](../scene/component/graphics/msl_component.cpp) uses both
  directions between the base set and render-specific sets. After a reload,
  check slot type, binding recreation and [which set the pass selected](graphics.md).

**Suggested isolation test:** write the same scalar twice, once from an
app-owned output and once via a scheduled node. Record value and dirty
flags before publication, after transfer and after acknowledgement.
Repeat with a second consumer. A correct value with no notification is
different from a missing task or an incompatible slot.
