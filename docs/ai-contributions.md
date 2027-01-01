# AI contributions to motor

**motor is my engine, and AI has made substantial contributions to its development.**

I designed the architecture and built the core systems, including the graphics
backends, the motor shading language (MSL), Wire, the scene graph, the task
system and the original profiler. I decide what to build, how it fits into
motor and what I merge.

I use ChatGPT and Codex for design discussions, implementation, debugging
and testing. In some cases, AI wrote entire post-processing passes or reworked
large parts of the shader compiler. Codex also helped write this page.

The linked commits illustrate that work. Some include both my edits and
AI-written code. I've grouped smaller changes under [Bugfixes](#bugfixes).

## Post-processing

My HDR pipeline already supported bloom and FXAA. Codex helped add
[runtime switches][stages], automatic routing between render targets and
[controls in the property sheet][properties]. Codex also implemented three
new passes in MSL.

- **[Screen-space ambient occlusion (SSAO)][ssao]** uses 16 randomized samples,
  optional surface normals and a separable bilateral blur.
- **[Screen-space directional occlusion (SSDO)][effects]** adds a diffuse color
  bounce from nearby surfaces visible on screen.
- **[Depth of field][effects]** simulates bokeh with five aperture shapes,
  including a hexagon and an oval.

## Shader parsing and generation

I wrote `core::document` for the OBJ importer. Codex adapted the
[MSL parser][parser] to use the same text index, added [direct line access][lines]
and made [whitespace normalization][normalization] explicit for OBJ and MTL.

The generators now [reuse built-in rules][rules] and [copy unchanged text][writer]
directly. HLSL 5, GLSL 4 and [GLSL ES 3.0][essl] share a shader writer.
On Direct3D 11, Codex traced slow compilation to render-target sampling.
The HLSL generator now emits [`SampleLevel` at mip level zero][sample-level]
for `rt_texture`.

For me, the performance measurements have been worth their weight in gold.
Codex wrote and ran benchmarks to separate the time spent parsing MSL,
generating shader code and compiling it in the backend. It then measured
how much sooner the planet demo was ready to render.

These Windows measurements come from separate comparisons. The parser and
writer tests used 14 HDR shaders. The demo measurement starts at `on_init`
and ends when the D3D11 pipeline is ready with SSDO enabled.

| Measurement | Before | After |
| --- | ---: | ---: |
| MSL parsing, Debug | 2,091 ms | 54.7 ms |
| MSL parsing, Release | 46.7 ms | 7.5 ms |
| HLSL 5 generation, Release (writer change only) | 47.8 ms | 12.6 ms |
| Planet demo on D3D11, Debug | 9.37 s | 1.60 s |

## OpenGL ES 3.0

Codex [ported my existing GLES3 backend to Gen4][gles] and restored the
Windows path through EGL and ANGLE. The work covered geometry, textures,
uniforms and render states. Codex also added [HDR framebuffers][fbo],
[array objects backed by 2D data textures][arrays], [streamout via transform
feedback][streamout] and [2D texture arrays][textures].

## Wire and the graph viewer

- The [automatic layout][layout] accounts for node sizes, branching paths and
  joins. The [connection viewer][connections] can show execution order, data
  connections or both. Hovering over a slot highlights the connected paths.
- Codex added [typed ports][ports] to my `time_trafo_node` and implemented
  [`update_sync_node`][sync]. Its `try_begin()` lets an application skip a
  graph update while the previous run is still in progress.

## CPU profiling

On the `profiling` branch, Codex extended my `MOTOR_PROBE` instrumentation
and profiling manager.

- [CPU probes][probes] record start times on a monotonic clock and identify
  the thread. They distinguish work, lock acquisition, waiting and idle time.
- The [interactive timeline][timeline] shows nested intervals per thread,
  with total and self time. You can pause, zoom and inspect an interval.
- [Phase lanes and synchronization markers][phases] show how work overlaps.
  [Application probes][callbacks] record each callback invocation, including
  multiple fixed updates between render calls.

## Platform support and tools

Codex added [per-monitor DPI support][dpi] on Windows so ImGui can draw text
at the framebuffer's native resolution.

Earlier commits marked `ChatGPT-Astra` include these changes.

- Removed the unconditional [`glFinish` at the end of each GL4 frame][gl4]
  and disabled GL error polling in Release builds.
- Extended the [debug renderer][primitives] with wireframe circles, spheres
  and arrows.
- Added a [versioned CMake package][cmake], test result logging and an
  [MSL mode for Emacs][emacs].

I also tried AI-written diagnostics for graphics resource access and later
[removed them][removed].

## Bugfixes

AI helped find, reproduce or fix issues in these areas.

- **Linux** — repairs to the existing [GLX context and Xlib window lifecycle][glx],
  [X11 wakeups and frame notifications][x11].
- **Windows and ImGui** — window sizing, modifier keys and keyboard shortcuts.
- **Concurrency and memory** — [thread pool shutdown][pool], task lifetimes,
  allocation tracking and concurrent reads of diagnostic data.
- **Networking and I/O** — [TCP connections and worker shutdown][tcp] on
  Windows and Linux, file subscriptions and [file change notifications][monitor].
- **Graphics and MSL** — render targets, buffer resizing, resource bindings,
  camera projections and [logical operators in shader expressions][operators].
- **Wire, animation and import** — node lifetimes, repeated slot connections,
  keyframe boundaries, glTF buffer paths, mesh attributes and Aseprite metadata.
- **Builds** — compiler warnings, missing includes and platform-specific build failures.

## Tests and experiments

AI-assisted work in [motor_suites](https://github.com/aconstlink/motor_suites)
and [motor_ai_suites](https://github.com/aconstlink/motor_ai_suites) includes
examples, benchmarks and regression tests. The radiosity and voxel cone
tracing experiments live in the suites. I also use AI to help document
technical decisions, write issues and plan milestones.

[stages]: https://github.com/aconstlink/motor/commit/7ced4943771d3c6c6f48d086e4974096c8a15110
[properties]: https://github.com/aconstlink/motor/commit/2543a7436a21d9f6eb89a6353af93c2c01cc050d
[ssao]: https://github.com/aconstlink/motor/commit/2f05338090dfb8bf72a1c9ba8a1a8e49767177b4
[effects]: https://github.com/aconstlink/motor/commit/13b2066d1847994ea24baa78b146112f34b6267b
[parser]: https://github.com/aconstlink/motor/commit/20ecb48918ebc1466111ee10b72a790650dbc2ab
[lines]: https://github.com/aconstlink/motor/commit/133cbccd7ce583fee09259a9d25218e1be4781d7
[normalization]: https://github.com/aconstlink/motor/commit/f993440fa6c3e56fd7686de6384d523299d7f15c
[rules]: https://github.com/aconstlink/motor/commit/6200e0c9a8c72a745b8d0959e2ff87210e067089
[writer]: https://github.com/aconstlink/motor/commit/9cb8b786008ac2416525f86cc99f770111dabd96
[essl]: https://github.com/aconstlink/motor/commit/f8c70cb8340bb27ef05411b6cfed6a0e24bdc408
[sample-level]: https://github.com/aconstlink/motor/commit/d83df2a9884003cf975bcd0291a12141bed56fc9
[gles]: https://github.com/aconstlink/motor/commit/061b2d9d2e1f8cddfd2c70f23bb42a03bc62672d
[fbo]: https://github.com/aconstlink/motor/commit/722243db0b8eb8680863efbaa9f95bc19cc210ff
[arrays]: https://github.com/aconstlink/motor/commit/e56fc5d3ba3d2980086d387a1e348ac5af607e38
[streamout]: https://github.com/aconstlink/motor/commit/6f587e332382ab0ab7340a78d2003bbaae2aa028
[textures]: https://github.com/aconstlink/motor/commit/a0c6f9e8dcb40c3ae2e00309fa1f8e1a5a5c9153
[layout]: https://github.com/aconstlink/motor/commit/0a9736231bd0224167c7d78dff398f10e87f5937
[connections]: https://github.com/aconstlink/motor/commit/493bafb8af0dfb8b94b58ee124784dde5fc06c75
[ports]: https://github.com/aconstlink/motor/commit/5d75f849e646f58a35dea1abb0ac513b12eb746b
[sync]: https://github.com/aconstlink/motor/commit/019f96bd36b0c4f44b05dea6ec5fb05e3e75c4c5
[probes]: https://github.com/aconstlink/motor/commit/ed56351656f0792dd9e8f70c9ea7c5846fdaf0f4
[timeline]: https://github.com/aconstlink/motor/commit/f42385f4e488f80dc9afd94646d3f8cab3745a5c
[phases]: https://github.com/aconstlink/motor/commit/66ced0d5b5328261c94a3a22086b954aee6bee7d
[callbacks]: https://github.com/aconstlink/motor/commit/1fc17389fd84e3166b192e6231daa238b4b9799b
[dpi]: https://github.com/aconstlink/motor/commit/341ebf003f7df442e25d253d68d003c4c520814b
[gl4]: https://github.com/aconstlink/motor/commit/4f5edf23935a3175d7f19d137d4a1f91afb71b76
[primitives]: https://github.com/aconstlink/motor/commit/032239916ef81d1971f881e75cf72911529653bb
[cmake]: https://github.com/aconstlink/motor/commit/8201afae2576c8e56d703eb7c2bf617e7a2fb7ad
[emacs]: https://github.com/aconstlink/motor/commit/b0ef58e514054e3491ba7bc7d8d1a39bc291c642
[removed]: https://github.com/aconstlink/motor/commit/a44abb71286e17e7d9178f34e9750bed5ee63b26
[glx]: https://github.com/aconstlink/motor/commit/7c8747cc59b0a677d91e5693d5917055e4e01907
[x11]: https://github.com/aconstlink/motor/commit/b9a9632afe6f99e9635639b6817f92e05811abd2
[pool]: https://github.com/aconstlink/motor/commit/3cf10f2d724fdfde1f2aeefd10b7d9e688745f4b
[tcp]: https://github.com/aconstlink/motor/commit/f58efffc3cad7cd9f317da9f9662618cce8033ed
[monitor]: https://github.com/aconstlink/motor/commit/47809f92a3c40efade3ac5866e17a91e7ad1e657
[operators]: https://github.com/aconstlink/motor/commit/10edde67553c98354ee7747af65f525201364d06
