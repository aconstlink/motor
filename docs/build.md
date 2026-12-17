# Build and verification

Run from the motor root. For a standalone check, use a dedicated build
directory outside the source tree. Replace the example path if already used.

```sh
cmake -S . -B ../build-motor-check -DCMAKE_BUILD_TYPE=Debug
cmake --build ../build-motor-check --config Debug
```

For a demo bug, configure the parent project instead, in a different build
directory. In motor_demos the parent CMakeLists.txt adds motor as a subdirectory.
Check CMAKE_HOME_DIRECTORY in the build cache before reusing a build.
Do not update the parent's motor submodule to its pinned revision while
working on an engine branch.

- See [README](../README.md#build) for supported platforms and dependency setup.
- A successful library build does not verify runtime behavior. Record the
  demo or test, configuration, backend, reproduction steps and observed result.
- Hand-written examples live in motor_suites. AI-written test applications
  belong in motor_ai_suites, not production. Verify the engine revision there
  before using a test result as evidence. Ask before changing another checkout.
