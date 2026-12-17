# Build and verification

## Choose the checkout before the build

From the engine root, check `git status -sb` and `git rev-parse HEAD`.
If motor is a submodule, compare with `git submodule status motor` from the
parent. A leading `+` may be intentional work on another revision. Do not
reset the submodule or update the parent pin just to run a test.

[README](../README.md#build) covers prerequisites and package installation.
[CMakeLists.txt](../CMakeLists.txt) requires CMake 3.20 and configures
module `api.h` files **in the source tree**. An out-of-tree build is not
read-only. Use source and link checks for documentation-only changes.

For an authorized standalone engine check, from the motor root:

```sh
cmake -S . -B ../build-motor-check -DCMAKE_BUILD_TYPE=Debug
cmake --build ../build-motor-check --config Debug
```

For integration, from the **motor_demos parent** instead:

```sh
cmake -S . -B ../build-demos-check -DCMAKE_BUILD_TYPE=Debug
cmake --build ../build-demos-check --config Debug --target 00_demo
```

Use distinct build directories. Check `CMAKE_HOME_DIRECTORY`, generator,
configuration and loaded DLLs/symbols before diagnosing an apparent stale
fix. On Windows, a running consumer can lock a shared DLL. Confirm the
process rather than deleting the build tree. An installed package and the
parent's `add_subdirectory(motor)` are different dependency paths.

## Pick the smallest consumer

These are **suggested checks**, not passing test results. Confirm active
`#if` blocks, `DATAPATH`, assets and the engine revision in that checkout.

| Consumer | Useful check |
| --- | --- |
| `motor_demos`: `00_demo` | Planet and separately loaded satellites, real clip selection and time routing. |
| `motor_demos`: `00_scene_test` | Dummy scene plus two simple glTF scenes. Check load, switch, scrub back and reload. |
| `motor_demos`: `01_scene_test` | Dummy scenes plus deliberately delayed [stalled_scene](../demo/scene/stalled_scene.hpp). Check overlap, time setback, release and shutdown during loading. |
| `motor_suites` | Hand-written examples. Look for `03_wire_animation`, the timed state machine in `suite_animation` or `02_camera_fit_shadow_mapping`. |
| `motor_ai_suites` | Isolated AI-written tests. Use a headless wire case for dependency and reconnect checks. Ask before changing another checkout. |

## Visible satellite, missing motion

1. **File:** inspect the exported glTF before debugging motor. Check animation
   names, channel targets, sampler accessors, interpolation, key counts,
   endpoint values and node TRS. Two equivalent endpoint rotations alone
   cannot describe the intended full revolution. Identical scale keys can
   hide an interpolation mismatch: the current [importer](../format/gltf/cgltf_module.cpp)
   uses linear spline paths; the STEP branch for scale is disabled.
2. **Import:** compare the file with the returned animation records for that
   specific root. The [demo loader](../demo/scene/loader.hpp) calls `get()`
   on the future and exits on a non-scene result. Do not expect a recoverable
   empty scene from this helper.
3. **Graph:** verify execution from the scheduled start through the imported
   merger, then inspect actual time and weight producers. Rebuild the viewer
   after reattachment. Select one clip at weight 1, all others at 0. Sample
   phases 0, 0.5 and 1 directly before introducing a repeating trigger.
4. **Pose:** compare clip time, track value, composed TRS, mixer output and
   computed world transform in that order. Check the first divergence. Use
   [the data path](architecture.md) and [ownership example](conventions.md)
   when the failure only appears on a second attachment.

**Prior observation, not a general Blender rule:** with Blender glTF I/O
5.1.19, reused stashed actions with unassigned strip slots were missing from
one Suzanne export. Recreating the affected stashes with the keyed action
slot selected restored the clips. Verify the exported file, not just the
active Action Editor selection. The reference `01_scene_planet/suzanne.gltf`
contains `satellite.appear` and `satellite.disappear` (scale) and
`satellite.rotate` (rotation and scale).

## Boundary and regression checks

- **Wire:** drive two branches into a join for 1,000 completed evaluations.
  Count one join per input cycle, compare both values, then switch the time
  source. Verify the initial copy, old-source isolation and independent dirty
  flags. Test scheduling through the task wrapper, not just direct execution.
- **Timeline:** compare uninterrupted play with forward jumps and backward
  scrubbing to the same timestamp. Include one millisecond before, at and
  after each boundary. Record state, leave/abort result, clip time and
  weights. Use identical input history. Check zero-duration cycles for a
  way to make progress; do not assume arbitrary external effects rewind.
- **Graphics:** compare the same camera and frame on GL4 and D3D11 where
  available. Distinguish debug/production windows from backend choice.
  Check [queue phases](threading.md) and repeat close/reopen for leaks.

Report revision, target, configuration, backend, input sequence, expected
and observed result, and untested paths. Compilation alone does not verify
an animation, a timing claim or the absence of a race.
