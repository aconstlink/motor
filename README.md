# motor

[![CMake on Linux with OpenGL](https://github.com/aconstlink/motor/actions/workflows/cmake-lin-gcc-gl.yml/badge.svg)](https://github.com/aconstlink/motor/actions/workflows/cmake-lin-gcc-gl.yml)
[![CMake on Win32 with DirectX 11](https://github.com/aconstlink/motor/actions/workflows/cmake-win32-dx11.yml/badge.svg)](https://github.com/aconstlink/motor/actions/workflows/cmake-win32-dx11.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](https://opensource.org/licenses/MIT)

motor is my personal C++20 real-time framework for graphics, tooling, runtime systems, and interactive applications.

I build motor for my own demos and game projects, and to explore how the systems behind them fit together. 

![motor demos: a wave of cubes, a mountain lake, and frustum culling with color-coded bounding boxes](docs/images/motor-overview.png)

## History

The motor repository started in 2023. Parts of its code originate from earlier
engines that I have been developing since 2011 and have continued to rework into motor.

## Project Structure

motor is split into libraries:

- `application`, `platform` - application callbacks, windows, and platform integration
- `graphics`, `gfx` - rendering backends, resources, cameras, lights, and rendering helpers
- `scene` - scene graph, components, visitors, and animation
- `msl`, `wire` - motor shading language, shader translation, and typed data-flow connections
- `math`, `geometry`, `noise`, `collide` - mathematics, geometry, and intersection tests
- `concurrent`, `io`, `format` - tasks, file/database access, and asset import
- `audio`, `controls` - audio and input
- `core`, `memory`, `log`, `profiling`, `tool`, `property` - utilities, diagnostics, and tooling

Third-party dependencies are integrated through CMake under `externals/`.
Examples and tests live in [motor_suites](https://github.com/aconstlink/motor_suites)
and [motor_ai_suites](https://github.com/aconstlink/motor_ai_suites).

## Build

motor supports Windows with OpenGL 4 and Direct3D 11, and Linux with X11/GLX OpenGL.

```bash
git clone --recursive https://github.com/aconstlink/motor.git
cd motor
cmake -S . -B build
cmake --build build
```

For an existing checkout, initialize missing submodules with:

```bash
git submodule update --init --recursive
```

## Install Package

```bash
cmake --build build --config Release
cmake --install build --config Release --prefix path/to/motor-package
```

Point `CMAKE_PREFIX_PATH` at the install directory in a consuming project:

```cmake
find_package(motor 0.2.0 EXACT CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE motor::complete)
```

Individual modules, such as `motor::math` or `motor::graphics`, can be linked instead.
The package uses exact version matching. Binary packages must match the consumer's
platform, architecture, compiler/runtime, and build configuration. Shared libraries
must be available to the runtime loader; system graphics dependencies are required
on the consuming machine.

## Status

Active development, currently focused on demos and scene-based integration tests.
APIs and internal systems are still evolving; motor is not a finished SDK.

## AI Usage

Building motor is how I explore engine design. I make the architectural
decisions, design the interfaces and write most of the code myself.

I use **agentic coding**, not **vibe coding**. For me, the difference is
that a working result alone isn't enough. I want to understand the code
and be able to maintain it myself.

I use ChatGPT to discuss technical ideas, track down bugs and help with
documentation. One of the most useful parts of that collaboration is testing:
while I work on the engine, ChatGPT can build a small application that
reproduces a bug or checks a rendering path. I keep those tests in
[motor_ai_suites](https://github.com/aconstlink/motor_ai_suites), separate
from my [hand-written tests](https://github.com/aconstlink/motor_suites).

For a small, self-contained engine feature, I may delegate the implementation
to a coding agent. I define the scope, the expected behavior and how to
verify it. The agent implements the change, runs focused tests and explains
the trade-offs. I review the diff and the test results before deciding
what goes into motor.

See [AGENTS.md](AGENTS.md) for the guidelines I use when working with AI.

## License

MIT License.
