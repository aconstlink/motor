# Working on motor

motor is a hand-written C++20 engine. Follow the author's [AI policy](README.md#ai-usage).
Discuss technical choices, investigate bugs and help with documentation. Do not
implement new production features. For bugs, explain the cause and propose a
minimal fix first. Edit engine code only on explicit request. A review, a
documentation task or a failing test is not permission to change the engine.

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

| Question | Read first |
| --- | --- |
| Scene, clip, slots or task edges? | [Architecture and animation flow](docs/architecture.md) |
| Callback order, queued draws, scene reload? | [Threading and lifetimes](docs/threading.md) |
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
