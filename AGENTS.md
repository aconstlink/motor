# Working on motor

motor is the author's personal C++20 engine. Follow the [AI policy](README.md#ai-usage).
The author makes the architectural and API decisions and reviews what goes
into the engine.

## Scope of assistance

Use **agentic coding**, not **vibe coding**. Work independently within an
approved task, but make the result easy for the author to inspect and maintain.
A successful build or a convincing demo does not replace code review.

- Discuss designs, investigate bugs, review code and help with documentation.
  Edit engine code only on explicit request. A review, a design discussion,
  a documentation task or a failing test is not permission to change it.
- For bugs, explain the cause and propose a minimal fix first.
- You may implement a **small, self-contained engine feature** after agreeing
  with the author on its behavior, interfaces, scope and how to verify it.
  Get explicit approval for that specific implementation before editing.
  Approval for a scaffold covers only the scaffold.
- Keep the change easy to review. If it needs a broader API change, a new
  dependency or a refactor outside the agreed scope, stop and ask first.
- Run focused checks. Explain how the implementation works, its limitations
  and what you tested. Identify AI-written code in your summary and in any
  requested commit message or pull request description.

## Start with the right checkout

- Check `git status -sb` and `git rev-parse --short HEAD` in **this** engine.
  Identify the parent application, its working changes and its submodule pin.
  The demos, hand-written suites and AI suites can use different motor revisions.
  Do not switch branches, update pins or clean up unrelated changes.
- On resume, read [HANDOFF.md](HANDOFF.md) and check it against the current
  diff. Follow one real caller all the way to the implementation, including
  the active preprocessor branch. A comment or an old example can be stale.
- Keep generated tests in `motor_ai_suites`. Ask before changing another checkout
  or a vendor. Commit, push, publish or open issues only when requested.

## Pick the investigation path

The motor wiki explains how to use the engine, with concepts, examples
and workflows across projects. These notes explain how to investigate
**this checkout**. Keep source paths, ownership boundaries, failure
modes and focused checks here. For example, document how to connect
slots in the wiki and where the dirty flag is consumed here. Recheck
the cited code before relying on an older note.

| Question | Read first |
| --- | --- |
| Scene, clip, state or task edges? | [Architecture and animation flow](docs/architecture.md) |
| Value arrived but no change notification? | [Wire, filters, properties and variable bridges](docs/wire.md) |
| Missing draw, stale shader values or wrong pass? | [Graphics, MSL, GL4 and D3D11](docs/graphics.md) |
| Silence, unexpected FFT values or repeated kicks? | [Audio capture, spectrum and onset](docs/audio.md) |
| Missing asset or stale import? | [I/O, cache, format registry and glTF](docs/io-format.md) |
| Wrong transform, mesh, box or visibility? | [Math, geometry, cameras and culling](docs/math-geometry.md) |
| Callback order, window readiness or wakeups? | [Application and desktop platforms](docs/threading.md#application-and-platform-diagnostics) |
| Queued draws, task waits or scene reload? | [Threading and lifetimes](docs/threading.md) |
| Missing nodes, zoom, seeking or wrong ImGui texture? | [Canvas, graph viewer, timeline and frontend](docs/tools.md) |
| Who keeps or releases this pointer? | [Ownership and editing conventions](docs/conventions.md) |
| How can I reproduce or verify this? | [Build and focused checks](docs/build.md) |
| Is this intentional or merely how it works now? | [Design decisions](docs/decisions.md) |

## Evidence and handoff

- **Source-confirmed:** cite a file and symbol, and the revision when relevant.
  **Observed:** give the test, configuration, backend and result. Neither
  establishes a guarantee for other platforms, builds or revisions.
- **Hypothesis:** explain the missing evidence and the smallest discriminating
  check. Keep proposals separate from author-confirmed design decisions.
- Report what was verified and what remains open. Replace the working notes
  in HANDOFF.md only on a handoff request. Keep lasting rationale in
  docs/decisions.md only after confirmation by the author. Do not record
  secrets, private conversations or machine-local paths.
